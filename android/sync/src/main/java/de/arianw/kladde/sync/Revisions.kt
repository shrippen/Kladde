package de.arianw.kladde.sync

import org.json.JSONObject
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/**
 * One entry HealthLog holds from [record]: its plain id [base], the [id] it was sent under, a
 * hash of its [content], its [place] (Revisions.placeOf; empty for a training or a day total).
 */
data class Sent(val record: String, val base: String, val id: String, val content: String, val place: String = "") {

    /** Nothing is held any more, but was: false for [takenBack]. */
    val held: Boolean get() = id.isNotEmpty()

    companion object {
        /** Kept of a record whose entries were deleted: should it come back, its plain id is used up. */
        fun takenBack(record: String) = Sent(record, "", "", "")
    }
}

/** What has to go to HealthLog, deletions first, and what it holds of each record after that. */
class Revision(val deletes: List<String>, val entries: List<JSONObject>, val sent: Map<String, List<Sent>>)

/** How a corrected entry replaces the old one, which is deleted first. */
enum class Replace {
    /**
     * Measurements: under a new id made of its content. HealthLog remembers deleted ids by
     * time and stage; one id for one content never meets another reading's place, whatever
     * order readings are moved and moved back in.
     *
     *   hc:42 (72.4 kg) ──corrected──▶ delete hc:42, send hc:42:9f3a01c7 (71.9 kg)
     */
    NEW_ID,

    /** Trainings: HealthLog forgets a deleted one, so the same id is free again. */
    SAME_ID,
}

/**
 * Compares what Health Connect holds with what was sent (LF-12). Only what a source names is
 * looked at: a record that is merely missing (new phone, no permission) is never deleted.
 */
class Revisions(
    private val store: QueueStore,
    private val replace: Replace,
    private val ignored: Set<String> = emptySet(), // fields that are no correction when they change
    private val held: Held = Held.NOTHING, // for records the phone knows nothing of
) {

    /**
     * [read]: the entries of each record in its present state, none if nothing of it counts.
     * [gone]: records deleted or absorbed by another one, each with the ids to delete if the
     * phone does not know what was sent. [doubtful]: read records that may have been sent in
     * another state without the phone knowing. [modified]: when each record last changed.
     */
    fun of(
        read: Map<String, List<JSONObject>>,
        gone: Map<String, List<String>>,
        doubtful: Set<String> = emptySet(),
        modified: Map<String, Instant> = emptyMap(),
    ): Revision {
        val deletes = linkedSetOf<String>()
        val entries = mutableListOf<JSONObject>()
        val sent = mutableMapOf<String, List<Sent>>()

        for ((record, unknown) in gone) {
            val old = store.sentOf(record)
            val ids = if (old.isEmpty()) held.idsOf(record).ifEmpty { unknown } else old.filter { it.held }.map { it.id }
            deletes += ids
            sent[record] = if (old.isEmpty() && ids.isEmpty()) emptyList() else listOf(Sent.takenBack(record))
        }

        for ((record, list) in read) {
            val noted = store.sentOf(record)
            val old = noted.ifEmpty { held.sentOf(record, list, modified[record]) }
            val now = list.map { state(record, it, list, old, record in doubtful || noted.isNotEmpty()) }
            deletes += outdated(old, now, record in doubtful)
            // Sent once more, a value would undo a time corrected in HealthLog. One the phone took
            // back goes again: its deletion may still wait.
            list.zip(now).filterNot { (entry, state) -> old.any { it.id == state.id } && held.holds(entry, state.id) }
                .forEach { (entry, state) -> entries += entry.put(ID, state.id) }
            sent[record] = if (now.isEmpty() && old.isNotEmpty()) listOf(Sent.takenBack(record)) else now.distinctBy { it.id }
        }
        return Revision(deletes.toList(), entries, sent)
    }

    /** [usedUp]: the phone may have deleted entries of [record] before, so a plain id is no longer free. */
    private fun state(record: String, entry: JSONObject, all: List<JSONObject>, old: List<Sent>, usedUp: Boolean): Sent {
        val base = entry.getString(ID)
        // Entries under one id (systolic, diastolic) are deleted together, so they change together.
        val content = store.fingerprint(all.filter { it.getString(ID) == base }.joinToString(transform = ::told))
        // An unreadable one (QueueStore.fingerprint) counts as unchanged.
        old.firstOrNull { it.base == base && it.content in setOf(content, "") }?.let { return it.copy(content = content) }

        // One HealthLog does not name goes under its plain id: deleted there, it stays deleted.
        val first = !usedUp && old.none { it.base == base }
        val id = if (first || replace == Replace.SAME_ID) base else "$base:$content"
        return Sent(record, base, id, content, placeOf(entry))
    }

    private fun outdated(old: List<Sent>, now: List<Sent>, doubtful: Boolean): List<String> {
        val unknown = if (old.isEmpty() && doubtful) now.map { it.base } else emptyList()
        return unknown + old.filter { o -> o.held && now.none { it.id == o.id && o.content in setOf(it.content, "") } }.map { it.id }
    }

    private fun told(entry: JSONObject): String {
        val copy = JSONObject(entry.toString())
        ignored.forEach(copy::remove)
        return copy.toString()
    }

    companion object {
        private const val ID = "externalId"

        /** Kind and time; a training has no kind and so no place. */
        fun placeOf(entry: JSONObject): String =
            if (entry.has("hkIdentifier")) "${entry.getString("hkIdentifier")}$AT${entry.getString("endDate")}" else ""

        fun timeOf(place: String): Instant = Instant.parse(place.substringAfter(AT))

        private const val AT = "@"

        /**
         * Day totals and heart-rate buckets overwrite under their id; only one that is left
         * without a record has to be deleted. [emptied]: the days a deletion or a move touched.
         * [kinds]: the ones read; a kind no longer allowed is missing, not deleted.
         */
        fun ofDays(entries: List<JSONObject>, emptied: Set<LocalDate>, kinds: Set<Kind>, zone: ZoneId, sentOf: (String) -> List<Sent>): Revision {
            val prefixes = kinds.map { "stats:${Mapper.idOf(it)}:" }
            val byDay = entries.groupBy { Mapper.dayOf(Instant.parse(it.getString("startDate")), zone) }
            val deletes = mutableListOf<String>()
            val sent = mutableMapOf<String, List<Sent>>()

            for (day in byDay.keys + emptied) {
                val record = "day:$day"
                val now = byDay[day].orEmpty().map { it.getString(ID) }.map { Sent(record, it, it, "") }
                val missing = sentOf(record) - now.toSet()
                val left = if (day in emptied) missing.filter { s -> prefixes.any(s.id::startsWith) && s.belongsTo(day, zone) } else emptyList()
                deletes += left.map { it.id }
                sent[record] = now + (missing - left.toSet())
            }
            return Revision(deletes, entries, sent)
        }

        /** A bucket sent from another time zone may lie on another day by now: not read, so not judged. */
        private fun Sent.belongsTo(day: LocalDate, zone: ZoneId): Boolean {
            val start = id.removePrefix("stats:${Mapper.HEART_RATE_ID}:")
            return start == id || Mapper.dayOf(Instant.parse(start), zone) == day
        }
    }
}
