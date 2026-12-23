package de.arianw.kladde.sync

import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.records.DistanceRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.request.ChangesTokenRequest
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
 * (WorkoutMapper) and adds heart rate, steps and distance of its time. Changed and deleted
 * trainings: Revisions.
 */
class WorkoutSource(
    private val client: HealthConnectClient,
    private val ranking: Ranking = Ranking(WorkoutMapper.DEFAULT_ORDER),
) {

    private val reader = HealthReader(client)

    /**
     * [entries] each under the record of its first section. [absorbed]: the other sections, no
     * longer a training of their own. [days]: of every section. [gone]: deleted records.
     * [doubtful]: changed trainings that may have been sent without the phone knowing.
     * [displaced]: by another app's training.
     */
    class Read(
        val entries: Map<String, JSONObject>,
        val cursor: String,
        val absorbed: Set<String> = emptySet(),
        val days: Map<String, Set<LocalDate>> = emptyMap(),
        val gone: Set<String> = emptySet(),
        val doubtful: Set<String> = emptySet(),
        val displaced: Set<String> = emptySet(),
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
        val today = Mapper.dayOf(now, zone)
        val backfill = DayWindow.range(today.minusDays(backfillDays - 1), today)
        val changed = { list: List<Change> ->
            SessionChanges.of(list, zone, daysOf) { r -> (r as? ExerciseSessionRecord)?.let { it.startTime to it.endTime } }
        }
        if (cursor == null || Cursor.isAgain(cursor)) {
            val missed = changed(reader.lastChanges(cursor))
            return read(newToken(), SessionChanges(backfill + missed.days, missed.gone, missed.changed), null, zone, now)
        }

        val changes = reader.changesSince(cursor)
            ?: return read(newToken(), SessionChanges(backfill), null, zone, now)
        return read(changes.next, changed(changes.list), since, zone, now)
    }

    // The token first: what changes while we read comes again next time (first write wins).
    private suspend fun newToken(): String = client.getChangesToken(ChangesTokenRequest(TYPES))

    private suspend fun read(token: String, changed: SessionChanges, since: Instant?, zone: ZoneId, now: Instant): Read {
        // What was held at the last read ended at most SETTLE before it.
        val held = Mapper.dayOf((since ?: now).minus(WorkoutMapper.SETTLE), zone)
        // A day early: a training over midnight, or one overlapping it, began the day before.
        val (start, _) = DayWindow.bounds((changed.days + held).min().minusDays(1), zone)
        val sessions = reader.all(ExerciseSessionRecord::class, start, now).map {
            Session(it.metadata.id, it.metadata.dataOrigin.packageName, it.exerciseType, it.title, it.startTime, it.endTime)
        }

        val choice = Sessions.select(sessions, ranking, changed.days, zone, now, WorkoutMapper.SETTLE, since)
        val workouts = choice.sent
        val entries = mutableMapOf<String, JSONObject>()
        for (group in clusters(workouts)) {
            val from = group.minOf { it.start }
            val to = group.maxOf { it.end }
            val samples = STAT_TYPES.flatMap { type -> reader.all(type, from, to).flatMap(RecordSamples::samplesOf) }
            group.associateTo(entries) { it.first.id to WorkoutMapper.entry(it, samples) }
        }
        val absorbed = workouts.flatMap { w -> w.sessions.drop(1).map { it.id } }.toSet()
        val sectionDays = workouts.flatMap { w -> w.sessions.map { it.id to w.days(zone) } }.toMap()
        val doubtful = workouts.filter { w -> w.sessions.any { it.id in changed.changed } }.map { it.first.id }.toSet()
        return Read(entries, token, absorbed, sectionDays, changed.gone, doubtful, choice.displaced)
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
    suspend fun apps(start: Instant, now: Instant): Set<String> =
        reader.all(ExerciseSessionRecord::class, start, now).map { it.metadata.dataOrigin.packageName }.toSet()

    companion object {
        private val CLUSTER_GAP: Duration = Duration.ofDays(1)

        val TYPES: Set<KClass<out Record>> = setOf(ExerciseSessionRecord::class)

        /** What a training's figures come from; read with DayTotalSource's permissions. */
        private val STAT_TYPES: List<KClass<out Record>> = listOf(HeartRateRecord::class, StepsRecord::class, DistanceRecord::class)
    }
}
