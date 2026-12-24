package de.arianw.kladde.sync

import kotlinx.coroutines.CancellationException
import org.json.JSONObject
import java.time.Duration
import java.time.Instant
import java.time.ZoneId

/**
 * One sync run: read the source, map, queue (with the new cursor, in one transaction),
 * upload, record the status.
 *
 *   Health Connect ──read──▶ samples ──Mapper──▶ batches ──QueueStore──▶ Uploader ──▶ HealthLog
 *                     cursor ───────────────────────────────┘ (same transaction)
 *                 ├──read──▶ sleep (SleepSource, own cursor) ──Mapper──▶ batches ─────┤
 *                 ├──read──▶ readings (ReadingSource, own cursor) ──Mapper──▶ batches ┤
 *                 └──read──▶ trainings (WorkoutSource, own cursor) ──▶ workout batches ┘
 *
 * A source that read its whole window is compared with what HealthLog holds first (Held).
 */
class SyncRunner(
    private val store: QueueStore,
    private val transport: Transport,
    private val zone: ZoneId = ZoneId.systemDefault(),
) {

    /** Reads new data; the source is a function so tests and other sources can stand in. */
    fun interface Reader<T> {
        suspend fun read(cursor: String?, zone: ZoneId, now: Instant): T
    }

    /** The same for what also needs to know when it was last read. */
    fun interface SinceReader<T> {
        suspend fun read(cursor: String?, since: Instant?, zone: ZoneId, now: Instant): T
    }

    /** [readings], [sleep], [workouts] null: not read (no permission for them yet). */
    suspend fun run(
        reader: Reader<DayTotalSource.Read>,
        trigger: Trigger,
        now: Instant = Instant.now(),
        readings: Reader<ReadingSource.Read>? = null,
        sleep: SinceReader<SleepSource.Read>? = null,
        workouts: SinceReader<WorkoutSource.Read>? = null,
    ): SyncStatus {
        store.startAgain()
        val before = store.status()
        val failed = linkedMapOf<Topic, String>()
        val held = HeldReader(transport)

        // Each source apart: one failing must not hold the others back.
        attempt(failed, Topic.DAY_TOTALS) { queueDays(reader.read(store.cursor(), zone, now), trigger) }
        attempt(failed, Topic.READINGS) {
            readings?.read(store.cursor(Stream.READINGS), zone, now)?.let { queueReadings(it, trigger, now, held) }
        }
        attempt(failed, setOf(Topic.SLEEP)) {
            sleep?.read(store.cursor(Stream.SLEEP), store.readAt(Stream.SLEEP), zone, now)?.let { queueSleep(it, trigger, now, held) }
        }
        attempt(failed, setOf(Topic.WORKOUTS)) {
            workouts?.read(store.cursor(Stream.WORKOUTS), store.readAt(Stream.WORKOUTS), zone, now)?.let { queueWorkouts(it, trigger, now, held) }
        }

        val error = failed.values.firstOrNull()
        val upload = Uploader(store, transport).flush(now)
        val ok = error == null && upload.outcome == Uploader.Outcome.EMPTY && upload.error == null
        val status = SyncStatus(
            lastRun = now,
            lastSuccess = if (ok) now else before.lastSuccess,
            lastError = error ?: upload.error,
            uploaded = upload.uploaded,
            errors = failed,
            refused = before.refused - upload.sent + upload.refused,
        )
        store.setStatus(status)
        return status
    }

    /** Runs [step]; its failure is noted at [topics]. */
    private inline fun attempt(failed: MutableMap<Topic, String>, topics: Set<Topic>, step: () -> Unit) {
        try {
            step()
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            topics.associateWithTo(failed) { describe(e) }
        }
    }

    private fun queueDays(read: DayTotalSource.Read, trigger: Trigger) {
        val mapped = Mapper.map(read.samples, zone)
        val revision = Revisions.ofDays(mapped.entries, read.emptied, read.kinds, zone, store::sentOf)
        store.enqueue(batches(revision, trigger), read.cursor, read.recordDays, seenOf(read.samples), revision.sent)
    }

    private fun queueReadings(read: ReadingSource.Read, trigger: Trigger, now: Instant, held: HeldReader) {
        val gone = read.gone.associateWith { id -> listOf("hc:$id") } + read.displaced.associateWith { emptyList() }
        val revision = Revisions(store, Replace.NEW_ID, held = held.readings(read.window))
            .of(entriesOf(read.samples), gone, read.doubtful, read.modified)
        store.enqueue(Stream.READINGS, batches(revision, trigger), read.cursor, now, seenOf(read.samples), sent = revision.sent)
    }

    private fun queueSleep(read: SleepSource.Read, trigger: Trigger, now: Instant, held: HeldReader) {
        // A night whose stages all fell away is read, but brings no sample.
        val nights = read.days.mapValues { emptyList<JSONObject>() } + entriesOf(read.samples)
        val revision = Revisions(store, Replace.NEW_ID, held = held.readings(read.window))
            .of(nights, (read.gone + read.displaced).associateWith { emptyList() }, modified = read.modified)
        store.enqueue(Stream.SLEEP, batches(revision, trigger), read.cursor, now, seenOf(read.samples), read.days, revision.sent)
    }

    private fun queueWorkouts(read: WorkoutSource.Read, trigger: Trigger, now: Instant, held: HeldReader) {
        val gone = read.gone.associateWith { id -> listOf("hc:$id") } + (read.absorbed + read.displaced).associateWith { emptyList() }
        val revision = Revisions(store, Replace.SAME_ID, WorkoutMapper.COUNTED, held.trainings(read.window))
            .of(read.entries.mapValues { (_, e) -> listOf(e) }, gone, read.doubtful)
        val batches = Batches.deletes(revision.deletes, Target.WORKOUTS_GONE) + Batches.make(revision.entries, trigger, Target.WORKOUTS)
        store.enqueue(Stream.WORKOUTS, batches, read.cursor, now, lastOf(read.entries.values), read.days, revision.sent)
    }

    /** Deletions first: what replaces them takes their place in time. */
    private fun batches(revision: Revision, trigger: Trigger): List<Batch> =
        Batches.deletes(revision.deletes, Target.MEASUREMENTS_GONE) + Batches.make(revision.entries, trigger)

    /** Each record's entries. */
    private fun entriesOf(samples: List<Sample>): Map<String, List<JSONObject>> =
        samples.groupBy { it.id }.mapValues { (_, list) -> Mapper.map(list, zone).entries }

    private fun seenOf(samples: List<Sample>): Map<Kind, Instant> =
        samples.groupBy { it.kind }.mapValues { (_, list) -> list.maxOf { it.end } }

    /** Trainings are no samples: when the last one ended. */
    private fun lastOf(workouts: Collection<JSONObject>): Map<Kind, Instant> =
        workouts.maxOfOrNull { Instant.parse(it.getString("endedAt")) }?.let { mapOf(Kind.WORKOUT to it) } ?: emptyMap()

    /**
     * Permission withdrawn (SecurityException), or Health Connect busy or rate-limited
     * (IllegalStateException, RemoteException …): the cursor did not move, the next run reads
     * again; what is queued is uploaded anyway. The same if HealthLog does not tell what it holds.
     */
    private fun describe(e: Exception): String {
        if (e is SecurityException) {
            return SyncError.permission(e.message)
        }
        if (e is NotToldException) {
            return e.code
        }
        // Storing what was read encrypts it: that can fail too.
        return keystoreError(e) ?: SyncError.healthConnect(e)
    }

    companion object {
        /** A kind that brought nothing for this long while others did is worth a warning (LF-24). */
        val SILENT_AFTER: Duration = Duration.ofHours(48)

        /** What a watch delivers every day; a scale or a cuff is used now and then. */
        val CONTINUOUS = setOf(Kind.STEPS, Kind.DISTANCE, Kind.HEART_RATE, Kind.RESTING_HEART_RATE, Kind.SLEEP_STAGE)

        /** Continuous kinds that went silent while at least one other kind still delivers. */
        fun silentKinds(lastSeen: Map<Kind, Instant>): Set<Kind> {
            val newest = lastSeen.values.maxOrNull() ?: return emptySet()
            return lastSeen.filter { (kind, at) -> kind in CONTINUOUS && Duration.between(at, newest) > SILENT_AFTER }.keys
        }
    }
}
