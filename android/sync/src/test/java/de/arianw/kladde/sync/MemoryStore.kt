package de.arianw.kladde.sync

import java.time.Instant
import java.time.LocalDate

/** QueueStore in memory for the tests; same contract as SqliteQueueStore. */
class MemoryStore : QueueStore {

    private class Row(val batch: Batch, val order: Long, var attempts: Int = 0, var due: Instant = Instant.EPOCH)

    private val rows = linkedMapOf<String, Row>()
    private var order = 0L
    private var cursor: String? = null
    private val cursors = mutableMapOf<Stream, String>()
    private val reads = mutableMapOf<Stream, Instant>()
    private val days = mutableMapOf<String, Set<LocalDate>>()
    private val sent = mutableMapOf<String, List<Sent>>()
    private val seen = mutableMapOf<Kind, Instant>()
    private var status = SyncStatus()
    private var again = false

    val keys: List<String> get() = rows.values.sortedBy { it.order }.map { it.batch.key }

    fun batch(key: String): Batch? = rows[key]?.batch

    override fun enqueue(batches: List<Batch>, cursor: String?, recordDays: Map<String, Set<LocalDate>>, seen: Map<Kind, Instant>,
        sent: Map<String, List<Sent>>) {
        for (b in batches) {
            rows.putIfAbsent(b.key, Row(b, order++))
        }
        days.putAll(recordDays)
        this.sent.putAll(sent)
        for ((k, t) in seen) {
            this.seen[k] = maxOf(this.seen[k] ?: t, t)
        }
        if (cursor != null) {
            this.cursor = cursor
        }
    }

    override fun enqueue(stream: Stream, batches: List<Batch>, cursor: String, readAt: Instant, seen: Map<Kind, Instant>,
        recordDays: Map<String, Set<LocalDate>>, sent: Map<String, List<Sent>>) {
        enqueue(batches, null, recordDays, seen, sent)
        cursors[stream] = cursor
        reads[stream] = readAt
    }

    override fun next(now: Instant): Pending? =
        rows.values.minByOrNull { it.order }?.takeIf { QueueStore.isDue(it.due, now) }?.let { Pending(it.batch, it.attempts) }

    override fun done(key: String) {
        rows.remove(key)
    }

    override fun retryAt(key: String, at: Instant) {
        rows[key]?.let {
            it.attempts++
            it.due = at
        }
    }

    override fun replace(key: String, with: Batch?, keepAttempts: Boolean) {
        val old = rows.remove(key) ?: return
        if (with != null) {
            rows[with.key] = Row(with, old.order, if (keepAttempts) old.attempts else 0)
        }
    }

    override fun cursor(): String? = cursor

    override fun cursor(stream: Stream): String? = cursors[stream]

    override fun readAt(stream: Stream): Instant? = reads[stream]

    override fun resetCursor() {
        again = true
    }

    override fun startAgain() {
        if (!again) {
            return
        }
        again = false
        cursor = cursor?.let(Cursor::again)
        cursors.replaceAll { _, c -> Cursor.again(c) }
    }

    override fun sentOf(record: String): List<Sent> = sent[record].orEmpty()

    override fun fingerprint(text: String): String = "%08x".format(text.hashCode())

    override fun daysOf(recordId: String): Set<LocalDate> = days[recordId].orEmpty()

    override fun pendingCount(): Int = rows.values.sumOf { it.batch.size }

    override fun waiting(): Map<Topic, Int> =
        rows.values.flatMap { Topic.countOf(it.batch).entries }.groupingBy { it.key }.fold(0) { sum, count -> sum + count.value }

    override fun lastSeen(): Map<Kind, Instant> = seen.toMap()

    override fun setStatus(status: SyncStatus) {
        this.status = status
    }

    override fun status(): SyncStatus = status
}
