package de.arianw.kladde.sync

import java.time.Instant
import java.time.LocalDate

/** A source beside the main one, with a cursor of its own (and when it last read). */
enum class Stream(val key: String) {
    READINGS("readings"),
    WORKOUTS("workouts"),
    SLEEP("sleep"),
}

/** The key of the queue is gone and with it the readings that waited; everything is read again. */
class QueueLostException : Exception()

/** A batch waiting for upload. */
class Pending(val batch: Batch, val attempts: Int)

/**
 * The durable side of the sync: batches waiting for upload, the source's cursor, which days
 * each day-total record went into, and what the status page shows.
 *
 * [enqueue] stores batches and the new cursor in one transaction: once the cursor moved,
 * the data is either uploaded or still in the queue, never lost (LF-23).
 */
interface QueueStore {

    fun enqueue(batches: List<Batch>, cursor: String?, recordDays: Map<String, Set<LocalDate>>, seen: Map<Kind, Instant>,
        sent: Map<String, List<Sent>> = emptyMap())

    /** A stream's batches, cursor, read time and what came, in one transaction like [enqueue]. */
    fun enqueue(stream: Stream, batches: List<Batch>, cursor: String, readAt: Instant, seen: Map<Kind, Instant>,
        recordDays: Map<String, Set<LocalDate>> = emptyMap(), sent: Map<String, List<Sent>> = emptyMap())

    /**
     * The oldest batch if it is due at [now], else null: the queue goes strictly in order,
     * a newer day total must not overtake an older one in backoff. Throws [QueueLostException].
     */
    fun next(now: Instant): Pending?

    fun done(key: String)

    fun retryAt(key: String, at: Instant)

    /**
     * Swap a batch for a smaller one in its place in the queue (null: drop it). [keepAttempts]
     * keeps the backoff growing (entries the server keeps failing), else it starts over.
     */
    fun replace(key: String, with: Batch?, keepAttempts: Boolean = false)

    fun cursor(): String?

    fun cursor(stream: Stream): String?

    /** When a stream last read; what it held then is due later. */
    fun readAt(stream: Stream): Instant?

    /** What HealthLog holds of a record (Revisions), counting what still waits here. */
    fun sentOf(record: String): List<Sent>

    /**
     * A short hash of an entry's content, with a secret of its own: a plain one would give the
     * value away to whoever tries them all. If the secret is lost, the contents noted before
     * become empty.
     */
    fun fingerprint(text: String): String

    /**
     * The next run reads everything again, after the changes since the last one (Cursor.again);
     * one under way still saves where it stands.
     */
    fun resetCursor()

    /** The start of a run: marks every cursor (Cursor.again) if [resetCursor] was asked since the last. */
    fun startAgain()

    /** The days a record went into, for re-reading them when it is deleted. */
    fun daysOf(recordId: String): Set<LocalDate>

    fun pendingCount(): Int

    /** How many entries of each kind wait. */
    fun waiting(): Map<Topic, Int>

    /** When each kind last brought data; the status page warns about a silent kind (LF-24). */
    fun lastSeen(): Map<Kind, Instant>

    fun setStatus(status: SyncStatus)

    fun status(): SyncStatus

    companion object {
        /**
         * A batch in backoff is due at [due]. One due more than the longest backoff ahead was
         * set by a clock that has since gone back (wrong date set by hand): due now, or the
         * strictly ordered queue would wait days behind it.
         */
        fun isDue(due: Instant, now: Instant): Boolean =
            !due.isAfter(now) || due.isAfter(now.plus(Uploader.LAST_RETRY))
    }
}

/** The last run as the status page shows it. */
data class SyncStatus(
    val lastRun: Instant? = null,
    val lastSuccess: Instant? = null,
    val lastError: String? = null,
    val uploaded: Int = 0,
    /** Kinds whose source could not be read in this run. */
    val errors: Map<Topic, String> = emptyMap(),
    /** Kinds with entries HealthLog refused for good, until one of the kind comes through. */
    val refused: Map<Topic, String> = emptyMap(),
)
