package de.arianw.kladde.sync

import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.records.ActiveCaloriesBurnedRecord
import androidx.health.connect.client.records.DistanceRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.records.TotalCaloriesBurnedRecord
import org.json.JSONObject
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlin.reflect.KClass

/**
 * Reads the exercise sessions of every app (Freeletics, the Pebble app, Google Fit …) for
 * /api/workouts/batch, with a changes token of its own.
 *
 * Each run reads the sessions around the days that changed and since the last read (a
 * training held until it settled comes again, however late the next run), maps them
 * (WorkoutMapper) and adds heart rate, steps, distance and energy of its time. Changed and deleted trainings:
 * Revisions.
 */
class WorkoutSource(
    client: HealthConnectClient,
    ranking: Ranking = Ranking(WorkoutMapper.DEFAULT_ORDER),
    private val allowed: Set<KClass<out Record>> = emptySet(), // of OPTIONAL_STATS: reading another one fails the run
) {

    private val reader = HealthReader(client)

    /** Total calories only beside the active ones: alone they would stand in where there are better ones. */
    private val stats = STAT_TYPES + OPTIONAL_STATS.intersect(allowed)
        .filter { it != TotalCaloriesBurnedRecord::class || ActiveCaloriesBurnedRecord::class in allowed }
    private val sessions = SessionReader(client, ExerciseSessionRecord::class, ranking, WorkoutMapper.SETTLE) {
        Session(it.metadata.id, it.metadata.dataOrigin.packageName, it.exerciseType, it.title, it.startTime, it.endTime)
    }

    /**
     * [entries] each under the record of its first section. [absorbed]: the other sections, no
     * longer a training of their own. [days]: of every section. [gone]: deleted records.
     * [doubtful]: changed trainings that may have been sent without the phone knowing.
     * [displaced]: by another app's training. [window]: see ReadingSource.Read.
     */
    class Read(
        val entries: Map<String, JSONObject>,
        val cursor: String,
        val absorbed: Set<String> = emptySet(),
        val days: Map<String, Set<LocalDate>> = emptyMap(),
        val gone: Set<String> = emptySet(),
        val doubtful: Set<String> = emptySet(),
        val displaced: Set<String> = emptySet(),
        val window: Instant? = null,
    )

    /** [since]: when the last read was, null for none. [daysOf]: the days of a record sent before. */
    suspend fun read(
        cursor: String?,
        since: Instant?,
        zone: ZoneId,
        backfillDays: Long,
        now: Instant,
        daysOf: (String) -> Set<LocalDate> = { emptySet() },
    ): Read {
        val found = sessions.read(cursor, since, zone, backfillDays, now, daysOf)

        val choice = found.choose(found.sessions)
        val workouts = choice.sent
        val entries = mutableMapOf<String, JSONObject>()
        for (group in clusters(workouts)) {
            val from = group.minOf { it.start }
            val to = group.maxOf { it.end }
            val samples = stats.flatMap { type -> reader.all(type, from, to).flatMap(RecordSamples::samplesOf) }
            group.associateTo(entries) { it.first.id to WorkoutMapper.entry(it, samples) }
        }
        val absorbed = workouts.flatMap { w -> w.sessions.drop(1).map { it.id } }.toSet()
        val sectionDays = workouts.flatMap { w -> w.sessions.map { it.id to w.days(zone) } }.toMap()
        val doubtful = workouts.filter { w -> w.sessions.any { it.id in found.changed.changed } }.map { it.first.id }.toSet()
        return Read(entries, found.cursor, absorbed, sectionDays, found.changed.gone, doubtful, choice.displaced, found.window)
    }

    /**
     * Trainings close in time, read together: few calls (Health Connect limits them), but
     * not the months between an old session a cloud sync rewrote and today's.
     */
    private fun clusters(workouts: List<SessionGroup>): List<List<SessionGroup>> {
        val out = mutableListOf<MutableList<SessionGroup>>()
        for (w in workouts.sortedBy { it.start }) {
            val last = out.lastOrNull()
            if (last != null && Duration.between(last.maxOf { it.end }, w.start) <= CLUSTER_GAP) {
                last += w
                continue
            }
            out += mutableListOf(w)
        }
        return out
    }

    /** The apps that wrote trainings from [start] on: the ones the user may put in order. */
    suspend fun apps(start: Instant, now: Instant): Set<String> = sessions.apps(start, now)

    companion object {
        private val CLUSTER_GAP: Duration = Duration.ofDays(1)

        val TYPES: Set<KClass<out Record>> = setOf(ExerciseSessionRecord::class)

        /** What a training's figures come from; read with DayTotalSource's permissions. */
        private val STAT_TYPES: List<KClass<out Record>> = listOf(HeartRateRecord::class, StepsRecord::class, DistanceRecord::class)

        /** The figures the user may leave out. */
        val OPTIONAL_STATS: Set<KClass<out Record>> = setOf(ActiveCaloriesBurnedRecord::class, TotalCaloriesBurnedRecord::class)
    }
}
