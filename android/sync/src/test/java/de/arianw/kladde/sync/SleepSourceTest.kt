package de.arianw.kladde.sync

import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.metadata.Metadata
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

class SleepSourceTest {

    private val zone = ZoneId.of("Europe/Berlin")
    private val morning = Instant.parse("2026-11-01T12:00:00Z")

    private fun night(id: String, app: String, from: String, to: String) = SleepSessionRecord(
        Instant.parse(from), null, Instant.parse(to), null,
        metadata = Metadata.autoRecordedWithId(id, androidx.health.connect.client.records.metadata.Device(type = 0)).let {
            FixtureRecords.withOrigin(it, app)
        },
    )

    private val pebble = night("p", RecordSamples.PEBBLE_APP, "2026-10-31T22:00:00Z", "2026-11-01T05:00:00Z")
    private val phone = night("s", SleepSource.SLEEP_AS_ANDROID_APP, "2026-10-31T21:50:00Z", "2026-11-01T05:10:00Z")

    private suspend fun ids(records: List<SleepSessionRecord>, now: Instant, ranking: Ranking = Ranking(SleepSource.DEFAULT_ORDER)): Set<String> {
        val fake = FakeHealthConnect()
        fake.records = records
        return SleepSource(fake.client, ranking).read(null, null, zone, 2, now).samples.map { it.id }.toSet()
    }

    @Test
    fun theWatchsNightWinsOverThePhones() = runBlocking {
        assertEquals(setOf("p"), ids(listOf(pebble, phone), morning))
    }

    @Test
    fun aNightOfOneAppAloneGoes() = runBlocking {
        assertEquals(setOf("s"), ids(listOf(phone), morning))
    }

    @Test
    fun aNightWaitsUntilTheWatchHadTimeToSync() = runBlocking {
        // 07:30 in Berlin, the phone's night ended an hour ago: the watch's may still come.
        assertEquals(emptySet<String>(), ids(listOf(phone), Instant.parse("2026-11-01T06:30:00Z")))
    }

    @Test
    fun aNightHeldBackGoesOnceSettledWithoutAChange() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(phone)
        val source = SleepSource(fake.client)
        val early = Instant.parse("2026-11-01T06:30:00Z")
        val first = source.read(null, null, zone, 2, early)
        assertEquals(emptyList<Sample>(), first.samples)

        // No change since: the night still goes, now that it settled.
        val next = source.read(first.cursor, early, zone, 2, morning)
        assertEquals(setOf("s"), next.samples.map { it.id }.toSet())
    }

    @Test
    fun aReorderKeepsTheWinnerOfANightAlreadySent() = runBlocking {
        // Pebble's night went; at 10:00 the user put Sleep as Android first, then read again.
        val ranking = Ranking(SleepSource.DEFAULT_ORDER).changed(listOf(SleepSource.SLEEP_AS_ANDROID_APP, RecordSamples.PEBBLE_APP), Instant.parse("2026-11-01T10:00:00Z"))
        assertEquals(setOf("p"), ids(listOf(pebble, phone), morning, ranking))
    }

    @Test
    fun appsNotInTheOrderRankAsTheListShowsThem() = runBlocking {
        // Shown alphabetically after the order (AppOrder.shown): Samsung above Withings,
        // though Withings' night began earlier.
        val withings = night("w", "com.withings.wiscale2", "2026-10-31T21:50:00Z", "2026-11-01T05:00:00Z")
        val samsung = night("x", "com.sec.android.app.shealth", "2026-10-31T22:10:00Z", "2026-11-01T05:00:00Z")
        assertEquals(setOf("x"), ids(listOf(withings, samsung), morning))
    }

    @Test
    fun aNightPastTheReorderKeepsTheSentOneOut() = runBlocking {
        // The watch stopped at 03:00, its night went at 07:00; the phone's ran to 07:30.
        // At 07:15 the user put Sleep as Android first, then read again.
        val watch = night("p", RecordSamples.PEBBLE_APP, "2026-10-31T23:00:00Z", "2026-11-01T03:00:00Z")
        val longer = night("s", SleepSource.SLEEP_AS_ANDROID_APP, "2026-10-31T22:50:00Z", "2026-11-01T07:30:00Z")
        val ranking = Ranking(SleepSource.DEFAULT_ORDER).changed(listOf(SleepSource.SLEEP_AS_ANDROID_APP, RecordSamples.PEBBLE_APP), Instant.parse("2026-11-01T07:15:00Z"))
        assertEquals(setOf("p"), ids(listOf(watch, longer), Instant.parse("2026-11-01T11:30:00Z"), ranking))
    }

    @Test
    fun theFirstReadTakesTheWindowAfterTheToken() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(pebble)

        // The night began before the window's only day, 1.11.
        val read = SleepSource(fake.client).read(null, null, zone, 1, morning)

        assertEquals(listOf("getChangesToken", "readRecords"), fake.calls)
        assertEquals(Instant.parse("2026-10-30T23:00:00Z") to morning, fake.ranges.single())
        assertEquals(setOf(LocalDate.parse("2026-10-31"), LocalDate.parse("2026-11-01")), read.days["p"])
        assertEquals("token-new", read.cursor)
    }

    @Test
    fun aDeletionFreesTheDaysOfTheRecord() = runBlocking {
        val fake = FakeHealthConnect()
        fake.changes = listOf(DeletionChange("d"))

        val read = SleepSource(fake.client).read("token-old", morning, zone, 1, morning) { setOf(LocalDate.parse("2026-10-20")) }

        assertEquals(listOf("token-old"), fake.tokens)
        assertTrue("getChangesToken" !in fake.calls)
        assertEquals(setOf("d"), read.gone)
        assertEquals("token-next", read.cursor)
        // A day before the freed one, in Berlin (summer time).
        assertEquals(Instant.parse("2026-10-18T22:00:00Z"), fake.ranges.single().first)
    }

    @Test
    fun anExpiredTokenReadsTheWindowAgain() = runBlocking {
        val fake = FakeHealthConnect()
        fake.tokenExpired = true
        fake.records = listOf(pebble)

        val read = SleepSource(fake.client).read("token-old", morning, zone, 2, morning)

        assertEquals(setOf("p"), read.samples.map { it.id }.toSet())
        assertEquals("token-new", read.cursor)
    }

    @Test
    fun aCursorMarkedAgainTellsWhatWasDeleted() = runBlocking {
        val fake = FakeHealthConnect()
        fake.changes = listOf(DeletionChange("d"))
        fake.records = listOf(pebble)

        val read = SleepSource(fake.client).read(Cursor.again("token-old"), morning, zone, 2, morning)

        assertEquals(listOf("token-old"), fake.tokens)
        assertEquals(setOf("d"), read.gone)
        assertEquals(setOf("p"), read.samples.map { it.id }.toSet())
        assertEquals("token-new", read.cursor)
    }

    @Test
    fun aHeldNightGoesEvenDaysLater() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(phone)

        val next = SleepSource(fake.client).read("token-old", Instant.parse("2026-11-01T06:30:00Z"), zone, 1, Instant.parse("2026-11-05T12:00:00Z"))

        assertEquals(setOf("s"), next.samples.map { it.id }.toSet())
    }

    @Test
    fun theAppsThatWroteSleep() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(pebble, phone)

        val apps = SleepSource(fake.client).apps(Instant.parse("2026-10-01T00:00:00Z"), morning)

        assertEquals(setOf(RecordSamples.PEBBLE_APP, SleepSource.SLEEP_AS_ANDROID_APP), apps)
    }
}
