package de.arianw.kladde.sync

import org.json.JSONObject
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import java.time.ZoneOffset
import java.time.format.DateTimeFormatter

/**
 * Samples to entries for HealthLog's POST /api/measurements/batch, which speaks HealthKit
 * identifiers in Apple's units. Same rules as core/mapper.cpp (checked by the shared
 * fixtures in tests/fixtures):
 *
 * - Steps, distance, active energy and flights: one total per local day (`stats:<id>:<YYYY-MM-DD>`, overwrites), so
 *   the samples of a day must be complete.
 * - Heart rate: 10-minute UTC buckets with average, min and max, about 144 a day.
 * - Readings (resting heart rate, weight, blood pressure …): one entry per reading, in the
 *   identifier's HealthKit unit ([READINGS]).
 * - Sleep: one entry per stage, duration in minutes, the HealthKit stage.
 */
object Mapper {

    const val STEPS_ID = "HKQuantityTypeIdentifierStepCount"
    const val DISTANCE_ID = "HKQuantityTypeIdentifierDistanceWalkingRunning"
    const val ACTIVE_ENERGY_ID = "HKQuantityTypeIdentifierActiveEnergyBurned"
    const val FLIGHTS_ID = "HKQuantityTypeIdentifierFlightsClimbed"
    const val HEART_RATE_ID = "HKQuantityTypeIdentifierHeartRate"
    const val SLEEP_ID = "HKCategoryTypeIdentifierSleepAnalysis"

    private const val BUCKET_MS = 10 * 60 * 1000L
    private const val MAX_EXTERNAL_ID = 120 // HealthLog's limit
    private const val UNIT_PER_MINUTE = "count/min"

    private val ISO: DateTimeFormatter =
        DateTimeFormatter.ofPattern("yyyy-MM-dd'T'HH:mm:ss.SSS'Z'").withZone(ZoneOffset.UTC)

    class Result(val entries: List<JSONObject>, val skipped: List<String>)

    /** Kinds sent as one total per local day, with HealthKit identifier and unit. */
    private val DAY_TOTALS: Map<Kind, Pair<String, String>> = mapOf(
        Kind.STEPS to (STEPS_ID to "count"),
        Kind.DISTANCE to (DISTANCE_ID to "m"),
        Kind.ACTIVE_ENERGY to (ACTIVE_ENERGY_ID to "kcal"),
        Kind.FLIGHTS_CLIMBED to (FLIGHTS_ID to "count"),
    )

    /** The identifier in the `stats:` ids of a kind sent as day totals or buckets. */
    fun idOf(kind: Kind): String = if (kind == Kind.HEART_RATE) HEART_RATE_ID else DAY_TOTALS.getValue(kind).first

    /** A reading's HealthKit identifier and unit; the sample's value / [divisor] is in it. */
    private class Quantity(val id: String, val unit: String, val divisor: Double = 1.0)

    private const val PERCENT = 100.0 // HealthKit sends percentages as fractions

    /** Same table as core/mapper.cpp; units as HealthLog reads them (apple-health-mapping.ts). */
    private val READINGS: Map<Kind, Quantity> = mapOf(
        Kind.RESTING_HEART_RATE to Quantity("HKQuantityTypeIdentifierRestingHeartRate", UNIT_PER_MINUTE),
        Kind.WEIGHT to Quantity("HKQuantityTypeIdentifierBodyMass", "kg"),
        Kind.BODY_FAT to Quantity("HKQuantityTypeIdentifierBodyFatPercentage", "%", PERCENT),
        Kind.LEAN_BODY_MASS to Quantity("HKQuantityTypeIdentifierLeanBodyMass", "kg"),
        Kind.BLOOD_PRESSURE_SYSTOLIC to Quantity("HKQuantityTypeIdentifierBloodPressureSystolic", "mmHg"),
        Kind.BLOOD_PRESSURE_DIASTOLIC to Quantity("HKQuantityTypeIdentifierBloodPressureDiastolic", "mmHg"),
        Kind.BLOOD_GLUCOSE to Quantity("HKQuantityTypeIdentifierBloodGlucose", "mg/dL"),
        Kind.OXYGEN_SATURATION to Quantity("HKQuantityTypeIdentifierOxygenSaturation", "fraction", PERCENT),
        Kind.HRV_RMSSD to Quantity("HKQuantityTypeIdentifierHeartRateVariabilityRMSSD", "ms"),
        Kind.RESPIRATORY_RATE to Quantity("HKQuantityTypeIdentifierRespiratoryRate", UNIT_PER_MINUTE),
        Kind.VO2_MAX to Quantity("HKQuantityTypeIdentifierVO2Max", "mL/(kg*min)"),
        Kind.BODY_TEMPERATURE to Quantity("HKQuantityTypeIdentifierBodyTemperature", "degC"),
    )

    /** The identifier a kind's entries go out with. */
    fun identifier(kind: Kind): String = when (kind) {
        Kind.HEART_RATE -> HEART_RATE_ID
        Kind.SLEEP_STAGE -> SLEEP_ID
        else -> DAY_TOTALS[kind]?.first ?: READINGS.getValue(kind).id
    }

    private class Bucket(var sum: Double = 0.0, var min: Double = 0.0, var max: Double = 0.0, var count: Int = 0)

    fun map(samples: List<Sample>, zone: ZoneId): Result {
        val entries = mutableListOf<JSONObject>()
        val skipped = mutableListOf<String>()
        val totals = DAY_TOTALS.keys.associateWith { sortedMapOf<LocalDate, Double>() }
        val buckets = sortedMapOf<Long, Bucket>()

        for (s in samples) {
            when (s.kind) {
                Kind.STEPS, Kind.DISTANCE, Kind.ACTIVE_ENERGY, Kind.FLIGHTS_CLIMBED -> {
                    // A sample counts for the local day it starts on.
                    val day = s.start.atZone(zone).toLocalDate()
                    val days = totals.getValue(s.kind)
                    days[day] = (days[day] ?: 0.0) + s.value
                }

                Kind.HEART_RATE -> {
                    val b = buckets.getOrPut(bucketStart(s.start).toEpochMilli()) { Bucket() }
                    // A sample that is a bucket already brings its own extremes.
                    val low = s.min ?: s.value
                    val high = s.max ?: s.value
                    b.min = if (b.count > 0) minOf(b.min, low) else low
                    b.max = if (b.count > 0) maxOf(b.max, high) else high
                    b.sum += s.value
                    b.count++
                }

                Kind.SLEEP_STAGE -> {
                    val stage = hkSleepStage(s.sleepStage, s.sessionHasKnownStages)
                    if (stage < 0) {
                        skipped += "sleep ${s.id}: stage ${s.sleepStage} is no part of the night"
                        continue
                    }
                    val id = "hc:${s.id}:${s.start.toEpochMilli()}"
                    if (id.length > MAX_EXTERNAL_ID) {
                        skipped += "sleep ${s.id}: id too long"
                        continue
                    }
                    val minutes = (s.end.toEpochMilli() - s.start.toEpochMilli()) / 60000.0
                    entries += entry(SLEEP_ID, minutes, "category", s.start, s.end, id).put("sleepStage", stage)
                }

                else -> {
                    // Systolic and diastolic share the record's id: HealthLog keys by type and id.
                    val q = READINGS.getValue(s.kind)
                    val id = "hc:${s.id}"
                    if (id.length > MAX_EXTERNAL_ID) {
                        skipped += "${s.kind.name.lowercase()} ${s.id}: id too long"
                        continue
                    }
                    entries += entry(q.id, s.value / q.divisor, q.unit, s.start, s.end, id)
                }
            }
        }

        for ((kind, days) in totals) {
            val (id, unit) = DAY_TOTALS.getValue(kind)
            addDays(entries, days, id, unit, zone)
        }

        for ((startMs, b) in buckets) {
            val start = Instant.ofEpochMilli(startMs)
            entries += entry(HEART_RATE_ID, b.sum / b.count, UNIT_PER_MINUTE, start, start.plusMillis(BUCKET_MS),
                "stats:$HEART_RATE_ID:${ISO.format(start)}")
                .put("valueMin", b.min)
                .put("valueMax", b.max)
        }
        return Result(entries, skipped)
    }

    /**
     * Health Connect sleep stage to HKCategoryValueSleepAnalysis (0 in bed, 1 asleep,
     * 2 awake, 3 core, 4 deep, 5 REM), or -1 when it is no part of the night.
     */
    fun hkSleepStage(healthConnectStage: Int, sessionHasKnownStages: Boolean): Int = when (healthConnectStage) {
        0 -> if (sessionHasKnownStages) -1 else 1 // unknown
        1 -> 2                                     // awake
        2 -> 1                                     // sleeping
        4 -> 3                                     // light
        5 -> 4                                     // deep
        6 -> 5                                     // REM
        7 -> 2                                     // awake in bed
        else -> -1                                 // out of bed (3), future stages
    }

    /** The local day a sample counts for; the source re-reads whole days with it. */
    fun dayOf(t: Instant, zone: ZoneId): LocalDate = t.atZone(zone).toLocalDate()

    /** Start of the 10-minute UTC bucket a heart-rate sample goes into. */
    fun bucketStart(t: Instant): Instant {
        val ms = t.toEpochMilli()
        return Instant.ofEpochMilli(ms - Math.floorMod(ms, BUCKET_MS))
    }

    /** The day a sample's total or bucket belongs to: its start, for heart rate its bucket's start. */
    fun dayOfSample(s: Sample, zone: ZoneId): LocalDate =
        dayOf(if (s.kind == Kind.HEART_RATE) bucketStart(s.start) else s.start, zone)

    private fun addDays(entries: MutableList<JSONObject>, days: Map<LocalDate, Double>, id: String, unit: String, zone: ZoneId) {
        for ((day, total) in days) {
            // Start and end at the day's midnight, as the iOS app sends it: HealthLog files a
            // value under its endDate, so the next midnight would show it a day late.
            val start = day.atStartOfDay(zone).toInstant()
            entries += entry(id, total, unit, start, start, "stats:$id:$day")
        }
    }

    private fun entry(id: String, value: Double, unit: String, start: Instant, end: Instant, externalId: String): JSONObject =
        JSONObject()
            .put("hkIdentifier", id)
            .put("value", value)
            .put("unit", unit)
            .put("startDate", ISO.format(start))
            .put("endDate", ISO.format(end))
            .put("externalId", externalId)
}
