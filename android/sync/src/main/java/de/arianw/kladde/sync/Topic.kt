package de.arianw.kladde.sync

import org.json.JSONObject

/**
 * A line of the status page (LF-24): what a user calls one kind. The two values of a blood
 * pressure are one, a training is one too. [key] is the app's name for it (app/qml/Metrics.js).
 */
enum class Topic(val key: String, val kinds: Set<Kind>) {
    STEPS("steps", setOf(Kind.STEPS)),
    DISTANCE("distance", setOf(Kind.DISTANCE)),
    ACTIVE_ENERGY("activeEnergy", setOf(Kind.ACTIVE_ENERGY)),
    FLIGHTS_CLIMBED("flightsClimbed", setOf(Kind.FLIGHTS_CLIMBED)),
    HEART_RATE("pulse", setOf(Kind.HEART_RATE)),
    RESTING_HEART_RATE("restingHeartRate", setOf(Kind.RESTING_HEART_RATE)),
    SLEEP("sleep", setOf(Kind.SLEEP_STAGE)),
    WORKOUTS("workouts", setOf(Kind.WORKOUT, Kind.TOTAL_ENERGY)),
    WEIGHT("weight", setOf(Kind.WEIGHT)),
    BODY_FAT("bodyFat", setOf(Kind.BODY_FAT)),
    LEAN_BODY_MASS("leanBodyMass", setOf(Kind.LEAN_BODY_MASS)),
    BLOOD_PRESSURE("bloodPressure", setOf(Kind.BLOOD_PRESSURE_SYSTOLIC, Kind.BLOOD_PRESSURE_DIASTOLIC)),
    BLOOD_GLUCOSE("glucose", setOf(Kind.BLOOD_GLUCOSE)),
    OXYGEN_SATURATION("oxygenSaturation", setOf(Kind.OXYGEN_SATURATION)),
    HRV("heartRateVariability", setOf(Kind.HRV_RMSSD)),
    RESPIRATORY_RATE("respiratoryRate", setOf(Kind.RESPIRATORY_RATE)),
    VO2_MAX("vo2Max", setOf(Kind.VO2_MAX)),
    BODY_TEMPERATURE("bodyTemperature", setOf(Kind.BODY_TEMPERATURE)),
    ;

    companion object {
        private val BY_ID: Map<String, Topic> = (entries - WORKOUTS).flatMap { topic ->
            topic.kinds.map { Mapper.identifier(it) to topic }
        }.toMap()

        /** What the main source reads (DayTotalSource); the others are a source's own. */
        val DAY_TOTALS = setOf(STEPS, DISTANCE, ACTIVE_ENERGY, FLIGHTS_CLIMBED, HEART_RATE)
        val READINGS = entries.toSet() - DAY_TOTALS - setOf(SLEEP, WORKOUTS)

        /** How many entries of a batch belong to each; [at]: only those at these places. */
        fun countOf(batch: Batch, at: Set<Int>? = null): Map<Topic, Int> {
            // Ids to delete say nothing of their kind.
            if (batch.target.deletes) {
                return emptyMap()
            }
            if (batch.target == Target.WORKOUTS) {
                return mapOf(WORKOUTS to (at?.size ?: batch.size)).filterValues { it > 0 }
            }
            val list = JSONObject(batch.body).getJSONArray(batch.target.key)
            return (0 until list.length()).filter { at == null || it in at }
                .mapNotNull { BY_ID[list.getJSONObject(it).optString("hkIdentifier")] }
                .groupingBy { it }.eachCount()
        }
    }
}
