package de.arianw.kladde.sync

import androidx.health.connect.client.records.ActiveCaloriesBurnedRecord
import androidx.health.connect.client.records.BloodGlucoseRecord
import androidx.health.connect.client.records.BloodPressureRecord
import androidx.health.connect.client.records.BodyFatRecord
import androidx.health.connect.client.records.BodyTemperatureRecord
import androidx.health.connect.client.records.DistanceRecord
import androidx.health.connect.client.records.FloorsClimbedRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.HeartRateVariabilityRmssdRecord
import androidx.health.connect.client.records.LeanBodyMassRecord
import androidx.health.connect.client.records.OxygenSaturationRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.RespiratoryRateRecord
import androidx.health.connect.client.records.RestingHeartRateRecord
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.records.Vo2MaxRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.DataOrigin
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.BloodGlucose
import androidx.health.connect.client.units.Energy
import androidx.health.connect.client.units.Length
import androidx.health.connect.client.units.Mass
import androidx.health.connect.client.units.Percentage
import androidx.health.connect.client.units.Pressure
import androidx.health.connect.client.units.Temperature
import org.json.JSONObject
import java.time.Instant

/**
 * The shared fixtures (Kladde's exchange format, core/hcjson.h) as Health Connect records,
 * so they go through [RecordSamples] as on the phone. What a fixture holds to be refused
 * (no id, unknown type, half a blood pressure, broken bucket) is listed in [Read.skipped].
 */
object FixtureRecords {

    class Read(private val records: List<Record>, private val buckets: List<Sample>, val skipped: List<String>) {
        val samples: List<Sample> get() = records.flatMap(RecordSamples::samplesOf) + buckets
    }

    private const val HEART_RATE = "HeartRate"
    private const val BLOOD_PRESSURE = "BloodPressure"

    private val BUILDERS: Map<String, (JSONObject, Metadata) -> Record> = mapOf(
        "Steps" to { r, m -> StepsRecord(r.time("start"), null, r.time("end"), null, r.getLong("count"), m) },
        "Distance" to { r, m ->
            DistanceRecord(r.time("start"), null, r.time("end"), null, Length.meters(r.getDouble("meters")), m)
        },
        "ActiveCaloriesBurned" to { r, m ->
            ActiveCaloriesBurnedRecord(r.time("start"), null, r.time("end"), null, Energy.kilocalories(r.getDouble("kcal")), m)
        },
        "FloorsClimbed" to { r, m -> FloorsClimbedRecord(r.time("start"), null, r.time("end"), null, r.getDouble("floors"), m) },
        "RestingHeartRate" to { r, m -> RestingHeartRateRecord(r.time("time"), null, r.getLong("bpm"), m) },
        "Weight" to { r, m -> WeightRecord(r.time("time"), null, Mass.kilograms(r.value()), m) },
        "BodyFat" to { r, m -> BodyFatRecord(r.time("time"), null, Percentage(r.value()), m) },
        "LeanBodyMass" to { r, m -> LeanBodyMassRecord(time = r.time("time"), zoneOffset = null, mass = Mass.kilograms(r.value()), metadata = m) },
        BLOOD_PRESSURE to { r, m ->
            BloodPressureRecord(time = r.time("time"), zoneOffset = null, metadata = m,
                systolic = Pressure.millimetersOfMercury(r.getDouble("systolic")),
                diastolic = Pressure.millimetersOfMercury(r.getDouble("diastolic")))
        },
        "BloodGlucose" to { r, m ->
            BloodGlucoseRecord(time = r.time("time"), zoneOffset = null, metadata = m, level = BloodGlucose.milligramsPerDeciliter(r.value()))
        },
        "OxygenSaturation" to { r, m -> OxygenSaturationRecord(r.time("time"), null, Percentage(r.value()), m) },
        "HeartRateVariabilityRmssd" to { r, m ->
            HeartRateVariabilityRmssdRecord(time = r.time("time"), zoneOffset = null, heartRateVariabilityMillis = r.value(), metadata = m)
        },
        "RespiratoryRate" to { r, m -> RespiratoryRateRecord(r.time("time"), null, r.value(), m) },
        "Vo2Max" to { r, m ->
            Vo2MaxRecord(time = r.time("time"), zoneOffset = null, metadata = m, vo2MillilitersPerMinuteKilogram = r.value())
        },
        "BodyTemperature" to { r, m ->
            BodyTemperatureRecord(time = r.time("time"), zoneOffset = null, metadata = m, temperature = Temperature.celsius(r.value()))
        },
        "SleepSession" to { r, m ->
            SleepSessionRecord(r.time("start"), null, r.time("end"), null, m, stages = r.objects("stages").map {
                SleepSessionRecord.Stage(it.time("start"), it.time("end"), it.getInt("stage"))
            })
        },
    )

    fun read(json: String): Read {
        val records = mutableListOf<Record>()
        val buckets = mutableListOf<Sample>()
        val skipped = mutableListOf<String>()

        for (r in JSONObject(json).objects("records")) {
            val type = r.getString("type")
            val id = r.optString("id")
            val app = r.optString("app")

            if (id.isEmpty()) {
                skipped += "$type: no id"
                continue
            }
            if (type == HEART_RATE) {
                heartRate(r, id, app, records, buckets, skipped)
                continue
            }
            val build = BUILDERS[type]
            if (build == null) {
                skipped += "$type $id: type not mapped"
                continue
            }
            if (type == BLOOD_PRESSURE && !(r.has("systolic") && r.has("diastolic"))) {
                skipped += "$type $id: half a reading"
                continue
            }
            records += build(r, metadata(id, app))
        }
        return Read(records, buckets, skipped)
    }

    fun metadata(id: String, app: String): Metadata = withOrigin(Metadata.manualEntryWithId(id), app)

    /** [m] as written by [app]: Health Connect sets the origin itself, so tests need reflection. */
    fun withOrigin(m: Metadata, app: String): Metadata {
        Metadata::class.java.getDeclaredField("dataOrigin").apply { isAccessible = true }.set(m, DataOrigin(app))
        return m
    }

    // Single readings make a series record; buckets with min and max are Health Connect's
    // aggregate, no record: samples right away, as DayTotalSource builds them.
    private fun heartRate(
        r: JSONObject, id: String, app: String,
        records: MutableList<Record>, buckets: MutableList<Sample>, skipped: MutableList<String>,
    ) {
        val readings = mutableListOf<HeartRateRecord.Sample>()

        for (p in r.objects("samples")) {
            val time = p.time("time")
            if (!p.has("min") && !p.has("max")) {
                readings += HeartRateRecord.Sample(time, p.getLong("bpm"))
                continue
            }
            val min = p.optDouble("min")
            val max = p.optDouble("max")
            if (min.isNaN() || max.isNaN()) {
                skipped += "$HEART_RATE $id: broken bucket"
                continue
            }
            buckets += Sample(Kind.HEART_RATE, id, app, time, time, p.getDouble("bpm"), min = min, max = max)
        }

        if (readings.isNotEmpty()) {
            records += HeartRateRecord(readings.first().time, null, readings.last().time, null, readings, metadata(id, app))
        }
    }

    private fun JSONObject.objects(key: String): List<JSONObject> {
        val array = optJSONArray(key) ?: return emptyList()
        return (0 until array.length()).map { array.getJSONObject(it) }
    }

    private fun JSONObject.time(key: String): Instant = Instant.parse(getString(key))

    private fun JSONObject.value(): Double = getDouble("value")
}
