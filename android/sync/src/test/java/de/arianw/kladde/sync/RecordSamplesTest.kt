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
import androidx.health.connect.client.records.TotalCaloriesBurnedRecord
import androidx.health.connect.client.records.Vo2MaxRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.units.BloodGlucose
import androidx.health.connect.client.units.Energy
import androidx.health.connect.client.units.Length
import androidx.health.connect.client.units.Mass
import androidx.health.connect.client.units.Percentage
import androidx.health.connect.client.units.Pressure
import androidx.health.connect.client.units.Temperature
import org.junit.Assert.assertEquals
import org.junit.Test
import java.time.Instant

/** Each kind's value in its unit, and the sleep rule, as the phone translates them. */
class RecordSamplesTest {

    private val app = "org.example.app"
    private val from = Instant.parse("2001-03-04T22:00:00Z")
    private val to = Instant.parse("2001-03-05T06:00:00Z")
    private val meta = FixtureRecords.metadata("r", app)

    private fun over(kind: Kind, value: Double) = Sample(kind, "r", app, from, to, value)

    private fun at(kind: Kind, value: Double) = Sample(kind, "r", app, from, from, value)

    /** A record, mostly in another unit than the sample's, and what it has to become. */
    private val cases: List<Pair<Record, List<Sample>>> = listOf(
        StepsRecord(from, null, to, null, 1234, meta) to listOf(over(Kind.STEPS, 1234.0)),
        DistanceRecord(from, null, to, null, Length.kilometers(1.5), meta) to listOf(over(Kind.DISTANCE, 1500.0)),
        ActiveCaloriesBurnedRecord(from, null, to, null, Energy.kilojoules(418.4), meta) to
            listOf(over(Kind.ACTIVE_ENERGY, 100.0)),
        ActiveCaloriesBurnedRecord(from, null, to, null, Energy.joules(8368.0), meta) to
            listOf(over(Kind.ACTIVE_ENERGY, 2.0)),
        TotalCaloriesBurnedRecord(from, null, to, null, Energy.kilojoules(836.8), meta) to
            listOf(over(Kind.TOTAL_ENERGY, 200.0)),
        FloorsClimbedRecord(from, null, to, null, 2.5, meta) to listOf(over(Kind.FLIGHTS_CLIMBED, 2.5)),
        HeartRateRecord(from, null, to, null, listOf(HeartRateRecord.Sample(from, 61)), meta) to
            listOf(at(Kind.HEART_RATE, 61.0)),
        RestingHeartRateRecord(from, null, 52, meta) to listOf(at(Kind.RESTING_HEART_RATE, 52.0)),
        WeightRecord(from, null, Mass.pounds(100.0), meta) to listOf(at(Kind.WEIGHT, 45.359237)),
        BodyFatRecord(from, null, Percentage(21.5), meta) to listOf(at(Kind.BODY_FAT, 21.5)),
        LeanBodyMassRecord(time = from, zoneOffset = null, mass = Mass.grams(56_800.0), metadata = meta) to
            listOf(at(Kind.LEAN_BODY_MASS, 56.8)),
        BloodPressureRecord(time = from, zoneOffset = null, metadata = meta,
            systolic = Pressure.millimetersOfMercury(122.0), diastolic = Pressure.millimetersOfMercury(79.0)) to
            listOf(at(Kind.BLOOD_PRESSURE_SYSTOLIC, 122.0), at(Kind.BLOOD_PRESSURE_DIASTOLIC, 79.0)),
        BloodGlucoseRecord(time = from, zoneOffset = null, metadata = meta, level = BloodGlucose.millimolesPerLiter(5.0)) to
            listOf(at(Kind.BLOOD_GLUCOSE, 90.0)),
        OxygenSaturationRecord(from, null, Percentage(97.0), meta) to listOf(at(Kind.OXYGEN_SATURATION, 97.0)),
        HeartRateVariabilityRmssdRecord(time = from, zoneOffset = null, heartRateVariabilityMillis = 42.5, metadata = meta) to
            listOf(at(Kind.HRV_RMSSD, 42.5)),
        RespiratoryRateRecord(from, null, 14.0, meta) to listOf(at(Kind.RESPIRATORY_RATE, 14.0)),
        Vo2MaxRecord(time = from, zoneOffset = null, metadata = meta, vo2MillilitersPerMinuteKilogram = 44.1) to
            listOf(at(Kind.VO2_MAX, 44.1)),
        BodyTemperatureRecord(time = from, zoneOffset = null, metadata = meta, temperature = Temperature.fahrenheit(98.6)) to
            listOf(at(Kind.BODY_TEMPERATURE, 37.0)),
        night() to listOf(over(Kind.SLEEP_STAGE, 0.0)),
    )

    private fun night(vararg stages: SleepSessionRecord.Stage) =
        SleepSessionRecord(from, null, to, null, meta, stages = stages.toList())

    /** The [hour]th hour of the night in [type]. */
    private fun stage(hour: Long, type: Int) =
        SleepSessionRecord.Stage(from.plusSeconds(3600 * hour), from.plusSeconds(3600 * (hour + 1)), type)

    /** Stage and whether the night counts as classified, of each sample. */
    private fun stages(night: SleepSessionRecord) =
        RecordSamples.samplesOf(night).map { it.sleepStage to it.sessionHasKnownStages }

    @Test
    fun everyKindKeepsItsValueInItsUnit() {
        for ((record, want) in cases) {
            val got = RecordSamples.samplesOf(record)
            val name = record.javaClass.simpleName

            assertEquals(name, want.map { it.copy(value = 0.0) }, got.map { it.copy(value = 0.0) })
            for ((w, g) in want.zip(got)) {
                assertEquals("$name ${w.kind}", w.value, g.value, 1e-6)
            }
        }
    }

    @Test
    fun everyKindHasACase() {
        // A new Kind fails here until it has a value above.
        assertEquals(Kind.entries.toSet() - Kind.WORKOUT, cases.flatMap { it.second }.map { it.kind }.toSet())
    }

    @Test
    fun aNightWithoutStagesIsOneBlock() {
        val block = RecordSamples.samplesOf(night()).single()

        assertEquals(over(Kind.SLEEP_STAGE, 0.0), block)
        assertEquals(SleepSessionRecord.STAGE_TYPE_UNKNOWN, block.sleepStage)
        assertEquals(false, block.sessionHasKnownStages)
    }

    @Test
    fun unknownAndOutOfBedDoNotClassifyANight() {
        val unknown = SleepSessionRecord.STAGE_TYPE_UNKNOWN
        val outOfBed = SleepSessionRecord.STAGE_TYPE_OUT_OF_BED

        assertEquals(listOf(unknown to false, outOfBed to false), stages(night(stage(0, unknown), stage(1, outOfBed))))
    }

    @Test
    fun oneKnownStageClassifiesTheNight() {
        val unknown = SleepSessionRecord.STAGE_TYPE_UNKNOWN
        val outOfBed = SleepSessionRecord.STAGE_TYPE_OUT_OF_BED
        val deep = SleepSessionRecord.STAGE_TYPE_DEEP
        val got = stages(night(stage(0, outOfBed), stage(1, unknown), stage(2, deep)))

        assertEquals(listOf(outOfBed to true, unknown to true, deep to true), got)
    }

    @Test
    fun aStageWithoutDurationIsDropped() {
        // Stage's constructor refuses end = start, so the test forces one.
        val empty = stage(1, SleepSessionRecord.STAGE_TYPE_DEEP)
        SleepSessionRecord.Stage::class.java.getDeclaredField("endTime")
            .apply { isAccessible = true }.set(empty, empty.startTime)
        val got = RecordSamples.samplesOf(night(stage(0, SleepSessionRecord.STAGE_TYPE_LIGHT), empty))

        assertEquals(listOf(SleepSessionRecord.STAGE_TYPE_LIGHT), got.map { it.sleepStage })
    }
}
