package de.arianw.kladde.sync

import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.Record
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/** One session (training, sleep) as Health Connect holds it, before any HealthLog mapping. */
data class Session(
    val id: String,
    val app: String,
    val type: Int, // ExerciseSessionRecord.EXERCISE_TYPE_*, 0 for sleep
    val title: String?,
    val start: Instant,
    val end: Instant,
)

/** One session, or the sections of one (Freeletics). */
class SessionGroup(val sessions: List<Session>) {
    val first: Session get() = sessions.first()
    val start: Instant get() = first.start
    val end: Instant get() = sessions.maxOf { it.end }

    fun overlaps(other: SessionGroup): Boolean = other.start < end && start < other.end

    /** The local days it touches. */
    fun days(zone: ZoneId): Set<LocalDate> = DayWindow.range(Mapper.dayOf(start, zone), Mapper.dayOf(end, zone))

    /** The gaps between the sections. */
    val pause: Duration get() = Duration.between(start, end) - sessions.fold(Duration.ZERO) { d, s -> d + Duration.between(s.start, s.end) }
}

/**
 * The app order over time: a session takes the order in force when it began, so a reorder
 * never changes the winner of one already sent (HealthLog would keep both). The beginning,
 * not the end: a rival of a sent session began before that one ended, so before any later
 * change, even if it ends after it.
 *
 *   past [Pebble, Sleep] until 1.11. 10:00, current [Sleep, Pebble]
 *   night began 31.10. 22:00 ─▶ Pebble's       night began 1.11. 22:00 ─▶ Sleep's
 */
class Ranking(val current: List<String>, val past: List<Era> = emptyList()) {

    /** [order] was in force for sessions that began before [until]. */
    class Era(val until: Instant, val order: List<String>)

    fun at(start: Instant): List<String> =
        past.filter { start.isBefore(it.until) }.minByOrNull { it.until }?.order ?: current

    /** The app in force first; those not in the order last, by name (as AppOrder.shown lists them). */
    fun <T> by(app: (T) -> String, start: (T) -> Instant): Comparator<T> = compareBy(
        { at(start(it)).let { order -> order.indexOf(app(it)).takeIf { i -> i >= 0 } ?: order.size } },
        { if (app(it) in at(start(it))) "" else app(it) },
    )

    /** After the user set [order] at [now]; the order before stays for what began until then. */
    fun changed(order: List<String>, now: Instant): Ranking =
        if (order == current) this else Ranking(order, past + Era(now, current))
}

/** What changed about sessions: the days to select again, the deleted records, the [changed] or new ones. */
class SessionChanges(val days: Set<LocalDate>, val gone: Set<String> = emptySet(), val changed: Set<String> = emptySet()) {

    companion object {
        /** [daysOf]: the days a session sent before lay on; a move or a deletion frees them for another app's. */
        fun of(changes: List<Change>, zone: ZoneId, daysOf: (String) -> Set<LocalDate>, rangeOf: (Record) -> Pair<Instant, Instant>?): SessionChanges {
            val days = mutableSetOf<LocalDate>()
            val gone = mutableSetOf<String>()
            val changed = mutableSetOf<String>()
            for (change in changes) {
                if (change is DeletionChange) {
                    days += daysOf(change.recordId)
                    gone += change.recordId
                    changed -= change.recordId
                    continue
                }
                val record = (change as? UpsertionChange)?.record ?: continue
                val (start, end) = rangeOf(record) ?: continue
                days += DayWindow.range(Mapper.dayOf(start, zone), Mapper.dayOf(end, zone)) + daysOf(record.metadata.id)
                gone -= record.metadata.id
                changed += record.metadata.id
            }
            return SessionChanges(days, gone, changed)
        }
    }
}

/**
 * Which sessions of several apps go to HealthLog.
 *
 *   sessions ──merge──▶ groups ──overlap: app order wins──▶ settled, on the days asked
 *
 * Sessions of one app and type at most [MAX_GAP] apart are one group. Where groups of two
 * apps overlap, only the one whose app comes first in the order stays; apps not in the order
 * come last, by name. A group goes only once it ended `settle` ago: by then its sections and
 * mostly the other apps' sessions are in; one that comes later takes the place of the one sent.
 *
 * What it displaces makes room in turn, so all that overlap in a row are decided together:
 *
 *   Pebble     ██            came late: sent
 *   Sleep       ████████     was sent: displaced
 *   Fit              ████    free now: sent, though nothing about its own day changed
 */
object Sessions {

    val MAX_GAP: Duration = Duration.ofMinutes(5)

    /** The groups to send, and the sessions they leave no room for: one sent before is taken back. */
    class Choice(val sent: List<SessionGroup>, val displaced: Set<String>)

    /**
     * The groups to send: merged, overlaps resolved, settled at [now], and in a row with one
     * touching [days] (changed) or settled since the last read at [since] (held then).
     */
    fun select(
        sessions: List<Session>,
        ranking: Ranking,
        days: Set<LocalDate>,
        zone: ZoneId,
        now: Instant,
        settle: Duration,
        since: Instant? = null,
    ): Choice {
        val kept = mutableListOf<SessionGroup>()
        val lost = mutableListOf<SessionGroup>()

        for (g in merge(sessions).sortedWith(ranking.by<SessionGroup>({ it.first.app }, { it.start }).thenBy { it.start })) {
            if (kept.none { it.overlaps(g) }) {
                kept += g
            } else {
                lost += g
            }
        }

        val settled = { g: SessionGroup -> !g.end.plus(settle).isAfter(now) }
        val asked = { g: SessionGroup ->
            val changed = Mapper.dayOf(g.start, zone) in days || Mapper.dayOf(g.end, zone) in days
            changed || (since != null && settled(g) && g.end.plus(settle).isAfter(since))
        }
        val sent = rows(kept + lost).filter { it.any(asked) }.flatten().filter { it in kept && settled(it) }
        return Choice(sent, lost.filter { l -> sent.any(l::overlaps) }.flatMap { l -> l.sessions.map { it.id } }.toSet())
    }

    /** The groups, those that overlap in a row together. */
    private fun rows(groups: List<SessionGroup>): List<List<SessionGroup>> {
        val out = mutableListOf<MutableList<SessionGroup>>()
        var end = Instant.MIN
        for (g in groups.sortedBy { it.start }) {
            if (out.isEmpty() || !g.start.isBefore(end)) {
                out += mutableListOf<SessionGroup>()
            }
            out.last() += g
            end = maxOf(end, g.end)
        }
        return out
    }

    /** Sessions of one app and type, at most [MAX_GAP] apart, as one group. */
    private fun merge(sessions: List<Session>): List<SessionGroup> {
        val out = mutableListOf<SessionGroup>()
        val valid = sessions.filter { it.end.isAfter(it.start) }

        for ((_, group) in valid.groupBy { it.app to it.type }) {
            var current = mutableListOf<Session>()
            for (s in group.sortedBy { it.start }) {
                if (current.isNotEmpty() && Duration.between(current.maxOf { it.end }, s.start) > MAX_GAP) {
                    out += SessionGroup(current)
                    current = mutableListOf()
                }
                current += s
            }
            if (current.isNotEmpty()) {
                out += SessionGroup(current)
            }
        }
        return out
    }
}
