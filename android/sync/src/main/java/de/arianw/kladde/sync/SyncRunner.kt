package de.arianw.kladde.sync

import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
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
 *                 ├──read──▶ readings (ReadingSource, own cursor) ──Mapper──▶ batches ┤
 *                 └──read──▶ trainings (WorkoutSource, own cursor) ──▶ workout batches ┘
 */
class SyncRunner(
    private val store: QueueStore,
    private val transport: Transport,
    private val zone: ZoneId = ZoneId.systemDefault(),
) {

    /** Reads new data; the source is a function so tests and other sources can stand in. */
    fun interface Reader {
        suspend fun read(cursor: String?, zone: ZoneId, now: Instant): DayTotalSource.Read
    }

    fun interface ReadingReader {
        suspend fun read(cursor: String?, zone: ZoneId, now: Instant): ReadingSource.Read
    }

    fun interface SleepReader {
        suspend fun read(cursor: String?, since: Instant?, zone: ZoneId, now: Instant): SleepSource.Read
    }

    fun interface WorkoutReader {
        suspend fun read(cursor: String?, since: Instant?, zone: ZoneId, now: Instant): WorkoutSource.Read
    }

    /** [readings], [sleep], [workouts] null: not read (no permission for them yet). */
    suspend fun run(
        reader: Reader,
        trigger: Trigger,
        now: Instant? = null,
        readings: ReadingReader? = null,
        sleep: SleepReader? = null,
        workouts: WorkoutReader? = null,
    ): SyncStatus = TURN.withLock {
        store.startAgain()
        // Not before its turn: totals read up to an earlier time would overwrite newer ones.
        read(reader, trigger, now ?: Instant.now(), readings, sleep, workouts)
    }

    private suspend fun read(
        reader: Reader,
        trigger: Trigger,
        now: Instant,
        readings: ReadingReader?,
        sleep: SleepReader?,
        workouts: WorkoutReader?,
    ): SyncStatus {
        val before = store.status()
        val failed = linkedMapOf<Topic, String>()

        try {
            val read = reader.read(store.cursor(), zone, now)
            val mapped = Mapper.map(read.samples, zone)
            val revision = Revisions.ofDays(mapped.entries, read.emptied, read.kinds, zone, store::sentOf)
            store.enqueue(batches(revision, trigger), read.cursor, read.recordDays, seenOf(read.samples), revision.sent)
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            fail(failed, Topic.DAY_TOTALS, e)
        }

        // Each source apart: one failing must not hold the others back.
        try {
            readings?.read(store.cursor(Stream.READINGS), zone, now)?.let {
                val revision = Revisions(store, Replace.NEW_ID)
                    .of(entriesOf(it.samples), it.gone.associateWith { id -> listOf("hc:$id") } + it.displaced.associateWith { emptyList() }, it.doubtful)
                store.enqueue(Stream.READINGS, batches(revision, trigger), it.cursor, now, seenOf(it.samples), sent = revision.sent)
            }
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            fail(failed, Topic.READINGS, e)
        }

        try {
            sleep?.read(store.cursor(Stream.SLEEP), store.readAt(Stream.SLEEP), zone, now)?.let {
                // A night whose stages all fell away is read, but brings no sample.
                val nights = it.days.mapValues { emptyList<JSONObject>() } + entriesOf(it.samples)
                val revision = Revisions(store, Replace.NEW_ID).of(nights, (it.gone + it.displaced).associateWith { emptyList() })
                store.enqueue(Stream.SLEEP, batches(revision, trigger), it.cursor, now, seenOf(it.samples), it.days, revision.sent)
            }
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            fail(failed, setOf(Topic.SLEEP), e)
        }

        try {
            workouts?.read(store.cursor(Stream.WORKOUTS), store.readAt(Stream.WORKOUTS), zone, now)?.let {
                val gone = it.gone.associateWith { id -> listOf("hc:$id") } + (it.absorbed + it.displaced).associateWith { emptyList() }
                val revision = Revisions(store, Replace.SAME_ID, WorkoutMapper.COUNTED)
                    .of(it.entries.mapValues { (_, e) -> listOf(e) }, gone, it.doubtful)
                val batches = Batches.deletes(revision.deletes, Target.WORKOUTS_GONE) + Batches.make(revision.entries, trigger, Target.WORKOUTS)
                store.enqueue(Stream.WORKOUTS, batches, it.cursor, now, lastOf(it.entries.values), it.days, revision.sent)
            }
        } catch (e: CancellationException) {
            throw e
        } catch (e: Exception) {
            fail(failed, setOf(Topic.WORKOUTS), e)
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

    private fun fail(failed: MutableMap<Topic, String>, topics: Set<Topic>, e: Exception) {
        topics.associateWithTo(failed) { describe(e) }
    }

    /**
     * Permission withdrawn (SecurityException), or Health Connect busy or rate-limited
     * (IllegalStateException, RemoteException …): the cursor did not move, the next run reads
     * again; what is queued is uploaded anyway.
     */
    private fun describe(e: Exception): String {
        if (e is SecurityException) {
            return "Health Connect: ${e.message ?: "no permission"}"
        }
        // Storing what was read encrypts it: that can fail too.
        return keystoreError(e) ?: "Health Connect: ${e.javaClass.simpleName}: ${e.message ?: ""}".trimEnd(' ', ':')
    }

    companion object {
        /** One run at a time: two would save their places over each other's. */
        private val TURN = Mutex()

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
