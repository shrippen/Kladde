package de.arianw.kladde.sync

import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.BloodGlucoseRecord
import androidx.health.connect.client.records.BloodPressureRecord
import androidx.health.connect.client.records.BodyFatRecord
import androidx.health.connect.client.records.BodyTemperatureRecord
import androidx.health.connect.client.records.HeartRateVariabilityRmssdRecord
import androidx.health.connect.client.records.LeanBodyMassRecord
import androidx.health.connect.client.records.OxygenSaturationRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.RespiratoryRateRecord
import androidx.health.connect.client.records.RestingHeartRateRecord
import androidx.health.connect.client.records.Vo2MaxRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.request.ChangesTokenRequest
import java.time.Duration
import java.time.Instant
import java.time.ZoneId
import java.util.TreeSet
import kotlin.reflect.KClass

/**
 * Reads single readings (weight, blood pressure, SpO₂ …) of every app, each one entry, with
 * a changes token of its own; only the [types] the user allowed.
 *
 * The cursor holds the types it was made for: when the allowed types change, a new token
 * and the backfill window again (a resend is a duplicate for HealthLog), after the changes
 * since the old one. Corrected and deleted readings: Revisions; one two apps wrote: Readings.
 */
class ReadingSource(
    private val client: HealthConnectClient,
    private val types: Set<KClass<out Record>>,
    private val ranking: Ranking = Ranking(DEFAULT_ORDER),
) {

    /**
     * [gone]: records deleted since the last read, and displaced ones that may have been sent
     * without the phone knowing. [displaced]: by another app's reading. [doubtful]: changed
     * records that may have been sent before without the phone knowing (before 0.3).
     * [modified]: when Health Connect last changed each. [window]: the start of the backfill
     * window if it was read whole, null if only changes were.
     */
    class Read(
        val samples: List<Sample>,
        val cursor: String,
        val gone: Set<String> = emptySet(),
        val doubtful: Set<String> = emptySet(),
        val displaced: Set<String> = emptySet(),
        val modified: Map<String, Instant> = emptyMap(),
        val window: Instant? = null,
    )

    private val reader = HealthReader(client)
    private val cursors = Cursor(types)

    /** [sentOf]: what was sent of a record before (QueueStore). */
    suspend fun read(cursor: String?, zone: ZoneId, backfillDays: Long, now: Instant, sentOf: (String) -> List<Sent> = { emptyList() }): Read {
        val token = cursors.tokenOf(cursor)
        if (token == null) {
            val missed = changed(reader.lastChanges(cursor))
            return backfill(missed, zone, backfillDays, now, sentOf)
        }

        val changes = reader.changesSince(token) ?: return backfill(Changed(), zone, backfillDays, now, sentOf)
        val changed = changed(changes.list)
        // What 0.2 sent within the window was noted by the update's read. Older than two days
        // and not noted: 0.2 may have sent it, or it only came late; the phone cannot tell.
        val (recent, _) = DayWindow.bounds(Mapper.dayOf(now, zone).minusDays(1), zone)
        val old = changed.readings.values.filter { it.time.isBefore(recent) }.map { it.id }.toSet()

        val times = timesOf(changed, sentOf)
        val choice = Readings.select(around(changed, times), ranking).only { felt(it, times) }
        val displaced = choice.displaced.map { it.id }.toSet()
        return Read(choice.kept.flatMap { it.samples }, cursors.of(changes.next),
            changed.gone + (displaced intersect old), old, displaced - old)
    }

    /** Each changed record's last state, and the deleted ones. */
    private class Changed(
        val readings: Map<String, Reading> = emptyMap(),
        val gone: Set<String> = emptySet(),
        val types: Set<KClass<out Record>> = emptySet(),
    )

    private fun changed(changes: List<Change>): Changed {
        val records = linkedMapOf<String, Record>()
        val gone = mutableSetOf<String>()
        for (change in changes) {
            if (change is DeletionChange) {
                records.remove(change.recordId)
                gone += change.recordId
                continue
            }
            val record = (change as? UpsertionChange)?.record ?: continue
            records[record.metadata.id] = record
            gone -= record.metadata.id
        }
        val readings = records.values.mapNotNull(Reading::of).associateBy { it.id }
        // A deletion does not say of what.
        val touched = if (gone.isEmpty()) types.filter { type -> records.values.any(type::isInstance) }.toSet() else types
        return Changed(readings, gone, touched)
    }

    /** When the changed and deleted readings are, and were when they were sent. */
    private fun timesOf(changed: Changed, sentOf: (String) -> List<Sent>): TreeSet<Instant> {
        val before = (changed.gone + changed.readings.keys).flatMap(sentOf).filter { it.place.isNotEmpty() }
        return (before.map { Revisions.timeOf(it.place) } + changed.readings.values.map { it.time }).toCollection(TreeSet())
    }

    /** Whether a change at one of [times] may decide about [r]. */
    private fun felt(r: Reading, times: TreeSet<Instant>): Boolean =
        times.subSet(r.time - Readings.REACH, true, r.time + Readings.REACH, true).isNotEmpty()

    /**
     * The changed readings and what lies around them and around the places they left: one app's
     * reading may displace another's, or make room for it. Changes close in time share one
     * read (Health Connect limits the calls), but not the years between an old one and today's.
     */
    private suspend fun around(changed: Changed, times: TreeSet<Instant>): Collection<Reading> {
        val found = clusters(times).flatMap { (first, last) -> readings(changed.types, first - MARGIN, last + MARGIN) }
        return (found.associateBy { it.id } + changed.readings).values
    }

    /** The first and last of [times] in each stretch without a gap over [CLUSTER_GAP]. */
    private fun clusters(times: TreeSet<Instant>): List<Pair<Instant, Instant>> {
        val out = mutableListOf<Pair<Instant, Instant>>()
        for (t in times) {
            val last = out.lastOrNull()
            if (last != null && Duration.between(last.second, t) <= CLUSTER_GAP) {
                out[out.lastIndex] = last.first to t
                continue
            }
            out += t to t
        }
        return out
    }

    private suspend fun backfill(missed: Changed, zone: ZoneId, backfillDays: Long, now: Instant, sentOf: (String) -> List<Sent>): Read {
        // The token first: what changes while we read comes again next time.
        val token = client.getChangesToken(ChangesTokenRequest(types))
        val (start, _) = DayWindow.bounds(Mapper.dayOf(now, zone).minusDays(backfillDays - 1), zone)
        // The readings in the window are read last: what changed since the last read may have changed again.
        val times = timesOf(missed, sentOf)
        val outside = around(missed, times).associateBy { it.id }
        val window = readings(types, start - MARGIN, now).associateBy { it.id }

        val all = (outside + window).values
        val leading = leadingTo(start, all)
        // What else lies in the margins only helps to decide.
        val choice = Readings.select(all, ranking).only { !it.time.isBefore(start) || it in leading || felt(it, times) }
        val displaced = choice.displaced.map { it.id }
        return Read(choice.kept.flatMap { it.samples }, cursors.of(token), missed.gone + displaced, missed.readings.keys,
            modified = choice.kept.associate { it.id to it.modified }, window = start)
    }

    /**
     * The readings before [start] in a row with the first one after it, so that the window
     * begins at a gap: across more than a minute none decides about another.
     *
     *   23:55    23:58:30 23:59:20 │ 00:00:10
     *   not asked ◀─ gap ─ leading │ in the window
     */
    private fun leadingTo(start: Instant, readings: Collection<Reading>): Set<Reading> =
        readings.groupBy { it.kind }.values.flatMap { ofKind ->
            val (before, inside) = ofKind.partition { it.time.isBefore(start) }
            var next = inside.minOfOrNull { it.time } ?: return@flatMap emptyList()
            before.filter { !it.time.isBefore(start - Readings.REACH) }.sortedByDescending { it.time }.takeWhile { r ->
                val close = Duration.between(r.time, next) <= Readings.SAME
                next = r.time
                close
            }
        }.toSet()

    private suspend fun readings(types: Set<KClass<out Record>>, start: Instant, end: Instant): List<Reading> =
        types.flatMap { type -> reader.all(type, start, end).mapNotNull(Reading::of) }

    /** The apps that wrote readings from [start] on: the ones the user may put in order. */
    suspend fun apps(start: Instant, now: Instant): Set<String> = readings(types, start, now).map { it.app }.toSet()

    companion object {
        /** A reading at the end of a change's reach is decided by others as far away again. */
        private val MARGIN: Duration = Readings.REACH.multipliedBy(2)

        private val CLUSTER_GAP: Duration = Duration.ofDays(30)

        /** The rest by name until the user puts them in order. */
        val DEFAULT_ORDER = listOf(RecordSamples.PEBBLE_APP)

        val TYPES: Set<KClass<out Record>> = setOf(
            RestingHeartRateRecord::class,
            WeightRecord::class,
            BodyFatRecord::class,
            LeanBodyMassRecord::class,
            BloodPressureRecord::class,
            BloodGlucoseRecord::class,
            OxygenSaturationRecord::class,
            HeartRateVariabilityRmssdRecord::class,
            RespiratoryRateRecord::class,
            Vo2MaxRecord::class,
            BodyTemperatureRecord::class,
        )
    }
}
