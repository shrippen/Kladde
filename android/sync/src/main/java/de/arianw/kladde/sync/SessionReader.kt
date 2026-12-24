package de.arianw.kladde.sync

import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.request.ChangesTokenRequest
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlin.reflect.KClass

/**
 * What the sources of sessions (sleep, workouts) share: which days to select again, the
 * records around them and the choice between apps (Sessions.select). A source says which
 * kind of record, how one reads as a [Session] and how long it waits ([settle]).
 *
 *   no cursor, "again", expired token ──▶ the window ────┐
 *   token ──▶ changes ──▶ their days (SessionChanges) ───┴─▶ records from a day early
 *
 * The stored cursor is the bare changes token, without a [Cursor] signature. It is on phones:
 * keep it.
 */
internal class SessionReader<T : Record>(
    private val client: HealthConnectClient,
    private val type: KClass<T>,
    private val ranking: Ranking,
    private val settle: Duration,
    private val session: (T) -> Session,
) {

    private val reader = HealthReader(client)

    /** [records] by id and as [sessions]; [choose]: between the apps, of those given. [window]: its start, if read whole. */
    class Found<T>(
        val cursor: String,
        val changed: SessionChanges,
        val records: Map<String, T>,
        val sessions: List<Session>,
        val choose: (List<Session>) -> Sessions.Choice,
        val window: Instant?,
    )

    /** [since]: when the last read was, null for none. [daysOf]: the days of a record sent before. */
    suspend fun read(
        cursor: String?,
        since: Instant?,
        zone: ZoneId,
        backfillDays: Long,
        now: Instant,
        daysOf: (String) -> Set<LocalDate>,
    ): Found<T> {
        val today = Mapper.dayOf(now, zone)
        val backfill = DayWindow.range(today.minusDays(backfillDays - 1), today)
        val (window, _) = DayWindow.bounds(backfill.min(), zone)
        val changed = { list: List<Change> -> SessionChanges.of(list, zone, daysOf, ::rangeOf) }
        if (cursor == null || Cursor.isAgain(cursor)) {
            val missed = changed(reader.lastChanges(cursor))
            return around(newToken(), SessionChanges(backfill + missed.days, missed.gone, missed.changed), null, zone, now, window)
        }

        val changes = reader.changesSince(cursor)
            ?: return around(newToken(), SessionChanges(backfill), null, zone, now, window)
        return around(changes.next, changed(changes.list), since, zone, now)
    }

    /** The apps that wrote such records from [start] on: the ones the user may put in order. */
    suspend fun apps(start: Instant, now: Instant): Set<String> =
        reader.all(type, start, now).map { it.metadata.dataOrigin.packageName }.toSet()

    // The token first: what changes while we read comes again next time (first write wins).
    private suspend fun newToken(): String = client.getChangesToken(ChangesTokenRequest(setOf(type)))

    private fun rangeOf(record: Record): Pair<Instant, Instant>? {
        if (!type.isInstance(record)) {
            return null
        }
        val read = session(type.java.cast(record)!!)
        return read.start to read.end
    }

    private suspend fun around(token: String, changed: SessionChanges, since: Instant?, zone: ZoneId, now: Instant, window: Instant? = null): Found<T> {
        // What was held at the last read ended at most settle before it.
        val held = Mapper.dayOf((since ?: now).minus(settle), zone)
        // A day early: a night begins the evening before, a training may run over midnight.
        val (start, _) = DayWindow.bounds((changed.days + held).min().minusDays(1), zone)
        val records = reader.all(type, start, now).associateBy { it.metadata.id }
        val choose = { list: List<Session> -> Sessions.select(list, ranking, changed.days, zone, now, settle, since) }
        return Found(token, changed, records, records.values.map(session), choose, window)
    }
}
