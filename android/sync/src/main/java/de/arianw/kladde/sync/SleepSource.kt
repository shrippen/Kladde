package de.arianw.kladde.sync

import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.SleepSessionRecord
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import kotlin.reflect.KClass

/**
 * Reads the sleep of every app (the Pebble app, Sleep as Android, Google Fit …) with a
 * changes token of its own. Where two apps saw the same night, the one first in [ranking]
 * stays (Sessions.select); a night goes once it ended [SETTLE] ago, so the watch's night,
 * synced later than the phone's, still wins.
 *
 * Each run reads the sessions around the days that changed and since the last read. Changed
 * and deleted nights: Revisions.
 */
class SleepSource(
    client: HealthConnectClient,
    ranking: Ranking = Ranking(DEFAULT_ORDER),
) {

    private val reader = SessionReader(client, SleepSessionRecord::class, ranking, SETTLE) {
        Session(it.metadata.id, it.metadata.dataOrigin.packageName, NO_TYPE, it.title, it.startTime, it.endTime)
    }

    /** [days]: every night read with its days, also one without a stage. [gone]: deleted records. [displaced]: by another app's night. [modified], [window]: see ReadingSource.Read. */
    class Read(
        val samples: List<Sample>,
        val cursor: String,
        val days: Map<String, Set<LocalDate>> = emptyMap(),
        val gone: Set<String> = emptySet(),
        val displaced: Set<String> = emptySet(),
        val modified: Map<String, Instant> = emptyMap(),
        val window: Instant? = null,
    )

    /** [since]: when the last read was, null for none. [daysOf]: the days of a record sent before. */
    suspend fun read(
        cursor: String?,
        since: Instant?,
        zone: ZoneId,
        backfillDays: Long,
        now: Instant,
        daysOf: (String) -> Set<LocalDate> = { emptySet() },
    ): Read {
        val found = reader.read(cursor, since, zone, backfillDays, now, daysOf)
        val records = found.records

        // One without a stage of sleep (only out of bed) brings nothing, so it displaces nothing.
        val (nightly, empty) = found.sessions.partition { Mapper.map(RecordSamples.samplesOf(records.getValue(it.id)), zone).entries.isNotEmpty() }
        val emptied = empty.filter { s -> SessionGroup(listOf(s)).days(zone).any { it in found.changed.days } }

        val choice = found.choose(nightly)
        val nights = choice.sent
        val samples = nights.flatMap { night -> night.sessions.flatMap { RecordSamples.samplesOf(records.getValue(it.id)) } }
        val nightDays = (nights.flatMap { it.sessions } + emptied).associate { it.id to SessionGroup(listOf(it)).days(zone) }
        return Read(samples, found.cursor, nightDays, found.changed.gone, choice.displaced,
            nightDays.keys.associateWith { records.getValue(it).metadata.lastModifiedTime }, found.window)
    }

    /** The apps that wrote sleep from [start] on: the ones the user may put in order. */
    suspend fun apps(start: Instant, now: Instant): Set<String> = reader.apps(start, now)

    companion object {
        private const val NO_TYPE = 0 // sleep has no sport

        const val SLEEP_AS_ANDROID_APP = "com.urbandroid.sleep"

        /** Owner, 1.11.2026: the Pebble app, then Sleep as Android, then Google Fit. */
        val DEFAULT_ORDER = listOf(RecordSamples.PEBBLE_APP, SLEEP_AS_ANDROID_APP, WorkoutMapper.FIT_APP)

        /** The Pebble app syncs the night from the watch later than the phone writes its own. */
        val SETTLE: Duration = Duration.ofHours(4)

        val TYPES: Set<KClass<out Record>> = setOf(SleepSessionRecord::class)
    }
}
