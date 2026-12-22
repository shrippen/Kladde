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
import java.time.Instant
import java.time.ZoneId
import java.time.ZoneOffset
import kotlin.reflect.KClass

/**
 * Reads single readings (weight, blood pressure, SpO₂ …) of every app, each one entry, with
 * a changes token of its own; only the [types] the user allowed.
 *
 * The cursor holds the types it was made for: when the allowed types change, a new token
 * and the backfill window again (a resend is a duplicate for HealthLog), after the changes
 * since the old one. Corrected and deleted readings: Revisions. Known gap: the same weighing
 * written by two apps comes twice (no app order for readings yet).
 */
class ReadingSource(
    private val client: HealthConnectClient,
    private val types: Set<KClass<out Record>>,
) {

    /**
     * [gone]: records deleted since the last read. [doubtful]: changed records that may have
     * been sent before without the phone knowing (before 0.3).
     */
    class Read(
        val samples: List<Sample>,
        val cursor: String,
        val gone: Set<String> = emptySet(),
        val doubtful: Set<String> = emptySet(),
    )

    private val reader = HealthReader(client)
    private val cursors = Cursor(types)

    /** [shared]: the places a record sent before shares with another one (QueueStore.sharedPlaces). */
    suspend fun read(cursor: String?, zone: ZoneId, backfillDays: Long, now: Instant, shared: (String) -> Set<String> = { emptySet() }): Read {
        val token = cursors.tokenOf(cursor)
        if (token == null) {
            val missed = changed(reader.lastChanges(cursor))
            val window = backfill(zone, backfillDays, now)
            return together(missed, neighbours(missed, shared) + window.samples, window.cursor, missed.records.keys)
        }

        val changes = reader.changesSince(token) ?: return backfill(zone, backfillDays, now)
        val changed = changed(changes.list)
        // What 0.2 sent within the window was noted by the update's read. Older than two days
        // and not noted: 0.2 may have sent it, or it only came late; the phone cannot tell.
        val (recent, _) = DayWindow.bounds(Mapper.dayOf(now, zone).minusDays(1), zone)
        val old = changed.records.filterValues { samples -> samples.any { it.start.isBefore(recent) } }.keys
        return together(changed, neighbours(changed, shared), cursors.of(changes.next), old)
    }

    /** The changed ones last: at a shared place HealthLog shows what came last. */
    private fun together(changed: Changed, others: List<Sample>, cursor: String, doubtful: Set<String>): Read {
        val unchanged = others.filter { it.id !in changed.records }.distinct()
        return Read(unchanged + changed.records.values.flatten(), cursor, changed.gone, doubtful)
    }

    /**
     * The readings that shared a place with one that changed or went: HealthLog keeps one row
     * for them, which goes with it, so the other is sent again. One read over all the places,
     * not one each: Health Connect limits the calls.
     */
    private suspend fun neighbours(changed: Changed, shared: (String) -> Set<String>): List<Sample> {
        val places = (changed.gone + changed.records.keys).flatMap(shared).toSet()
        if (places.isEmpty()) {
            return emptyList()
        }
        val times = places.map(Revisions::timeOf)
        val found = samples(times.min(), times.max().plusMillis(1)).groupBy { it.id }
        return found.values.filter { record -> placesOf(record).any { it in places } }.flatten()
    }

    private fun placesOf(record: List<Sample>): List<String> = Mapper.map(record, ZoneOffset.UTC).entries.map(Revisions::placeOf)

    /** Each changed record's last state, and the deleted ones. */
    private class Changed(val records: Map<String, List<Sample>>, val gone: Set<String>)

    private fun changed(changes: List<Change>): Changed {
        val records = linkedMapOf<String, List<Sample>>()
        val gone = mutableSetOf<String>()
        for (change in changes) {
            if (change is DeletionChange) {
                records.remove(change.recordId)
                gone += change.recordId
                continue
            }
            val record = (change as? UpsertionChange)?.record ?: continue
            records[record.metadata.id] = RecordSamples.samplesOf(record)
            gone -= record.metadata.id
        }
        return Changed(records, gone)
    }

    private suspend fun backfill(zone: ZoneId, backfillDays: Long, now: Instant): Read {
        // The token first: what changes while we read comes again next time.
        val token = client.getChangesToken(ChangesTokenRequest(types))
        val (start, _) = DayWindow.bounds(Mapper.dayOf(now, zone).minusDays(backfillDays - 1), zone)

        val samples = samples(start, now)
        return Read(samples, cursors.of(token))
    }

    private suspend fun samples(start: Instant, end: Instant): List<Sample> =
        types.flatMap { type -> reader.all(type, start, end).flatMap(RecordSamples::samplesOf) }

    companion object {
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
