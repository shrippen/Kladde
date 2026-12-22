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
     */
    class Read(
        val samples: List<Sample>,
        val cursor: String,
        val gone: Set<String> = emptySet(),
        val doubtful: Set<String> = emptySet(),
        val displaced: Set<String> = emptySet(),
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
        val choice = Readings.select(around(changed, times), ranking)
        val near = { r: Reading -> times.subSet(r.time - Readings.SAME, true, r.time + Readings.SAME, true).isNotEmpty() }
        val displaced = choice.displaced.filter(near).map { it.id }.toSet()
        return Read(choice.kept.filter(near).flatMap { it.samples }, cursors.of(changes.next),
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

    /**
     * The changed readings and what lies around them and around the places they left: one app's
     * reading may displace another's, or make room for it. One read over all the time between,
     * not one for each: Health Connect limits the calls.
     */
    private suspend fun around(changed: Changed, times: TreeSet<Instant>): Collection<Reading> {
        if (times.isEmpty()) {
            return emptyList()
        }
        val found = readings(changed.types, times.first() - MARGIN, times.last() + MARGIN)
        return (found.associateBy { it.id } + changed.readings).values
    }

    private suspend fun backfill(missed: Changed, zone: ZoneId, backfillDays: Long, now: Instant, sentOf: (String) -> List<Sent>): Read {
        // The token first: what changes while we read comes again next time.
        val token = client.getChangesToken(ChangesTokenRequest(types))
        val (start, _) = DayWindow.bounds(Mapper.dayOf(now, zone).minusDays(backfillDays - 1), zone)
        // The readings in the window are read last: what changed since the last read may have changed again.
        val outside = around(missed, timesOf(missed, sentOf)).associateBy { it.id }
        val window = readings(types, start, now).associateBy { it.id }

        val choice = Readings.select((outside + window).values, ranking)
        val displaced = choice.displaced.map { it.id }
        return Read(choice.kept.flatMap { it.samples }, cursors.of(token), missed.gone + displaced, missed.readings.keys)
    }

    private suspend fun readings(types: Set<KClass<out Record>>, start: Instant, end: Instant): List<Reading> =
        types.flatMap { type -> reader.all(type, start, end).mapNotNull(Reading::of) }

    /** The apps that wrote readings from [start] on: the ones the user may put in order. */
    suspend fun apps(start: Instant, now: Instant): Set<String> = readings(types, start, now).map { it.app }.toSet()

    companion object {
        /** Beyond this no reading decides about one in the middle, but for a chain of them. */
        private val MARGIN: Duration = Readings.SAME.multipliedBy(5)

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
