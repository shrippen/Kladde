package de.arianw.kladde.sync

import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.ActiveCaloriesBurnedRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.ExerciseSessionRecord.Companion.EXERCISE_TYPE_RUNNING
import androidx.health.connect.client.records.TotalCaloriesBurnedRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Energy
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

class WorkoutSourceTest {

    private val zone = ZoneId.of("Europe/Berlin")
    private val now = Instant.parse("2026-11-01T12:00:00Z")

    // Sessions a day apart, so each is its own training.
    private fun run(id: String, daysAgo: Long) = Instant.parse("2026-10-31T10:00:00Z").minusSeconds(daysAgo * 86400).let {
        ExerciseSessionRecord(it, null, it.plusSeconds(1800), null, Metadata.manualEntryWithId(id), EXERCISE_TYPE_RUNNING)
    }

    private fun ids(read: WorkoutSource.Read) = read.entries.values.map { it.getString("externalId") }

    @Test
    fun theFirstReadTakesTheWindowAndSetsTheCursor() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(run("r1", 0))

        val read = WorkoutSource(fake.client).read(null, null, zone, 3, now)

        assertTrue("getChanges" !in fake.calls)
        assertEquals(listOf("hc:r1"), ids(read))
        assertEquals("token-new", read.cursor)
        // The day before the window's first day, in Berlin, up to now.
        assertEquals(Instant.parse("2026-10-28T23:00:00Z") to now, fake.ranges.first())
    }

    @Test
    fun aLaterReadFollowsTheChanges() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(run("r1", 0))
        fake.changes = listOf(UpsertionChange(run("r1", 0)))

        val read = WorkoutSource(fake.client).read("token-new", now.minusSeconds(86400), zone, 3, now)

        assertTrue("getChangesToken" !in fake.calls)
        assertEquals(listOf("hc:r1"), ids(read))
        assertEquals("token-next", read.cursor)
    }

    @Test
    fun withoutChangesNothingNewComes() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(run("r1", 0))

        val read = WorkoutSource(fake.client).read("token-new", now.minusSeconds(60), zone, 3, now)

        assertEquals(emptyList<String>(), ids(read))
        assertEquals("token-next", read.cursor)
    }

    @Test
    fun anExpiredTokenReadsTheWindowAgain() = runBlocking {
        val fake = FakeHealthConnect()
        fake.tokenExpired = true
        fake.records = listOf(run("r1", 0))

        val read = WorkoutSource(fake.client).read("token-old", now.minusSeconds(60), zone, 3, now)

        assertTrue("getChangesToken" in fake.calls)
        assertEquals(listOf("hc:r1"), ids(read))
        assertEquals("token-new", read.cursor)
    }

    @Test
    fun recordsComeOverSeveralPages() = runBlocking {
        val fake = FakeHealthConnect()
        fake.recordsPerPage = 2
        fake.records = (0L..4L).map { run("r$it", it) }

        val read = WorkoutSource(fake.client).read(null, null, zone, 7, now)

        assertEquals(setOf("hc:r0", "hc:r1", "hc:r2", "hc:r3", "hc:r4"), ids(read).toSet())
    }

    @Test
    fun changesComeOverSeveralPages() = runBlocking {
        val fake = FakeHealthConnect()
        fake.changesPerPage = 2
        fake.records = (0L..4L).map { run("r$it", it) }
        fake.changes = fake.records.map { UpsertionChange(it) }

        val read = WorkoutSource(fake.client).read("token-new", now.minusSeconds(60), zone, 7, now)

        assertEquals(3, fake.calls.count { it == "getChanges" })
        assertEquals(setOf("hc:r0", "hc:r1", "hc:r2", "hc:r3", "hc:r4"), ids(read).toSet())
        assertEquals("token-next", read.cursor)
    }

    private fun training(id: String, app: String, from: String, to: String) = ExerciseSessionRecord(
        Instant.parse(from), null, Instant.parse(to), null,
        withOrigin(Metadata.manualEntryWithId(id), app), EXERCISE_TYPE_RUNNING,
    )

    @Test
    fun theTokenComesBeforeTheRecords() = runBlocking {
        val fake = FakeHealthConnect()

        WorkoutSource(fake.client).read(null, null, zone, 1, now)

        assertEquals(listOf("getChangesToken", "readRecords"), fake.calls)
    }

    @Test
    fun aDeletionFreesTheDaysOfTheRecord() = runBlocking {
        val fake = FakeHealthConnect()
        fake.changes = listOf(DeletionChange("d"))

        val read = WorkoutSource(fake.client).read("token-old", now, zone, 1, now) { setOf(LocalDate.parse("2026-10-20")) }

        assertEquals(listOf("token-old"), fake.tokens)
        assertEquals(setOf("d"), read.gone)
        assertEquals(Instant.parse("2026-10-18T22:00:00Z"), fake.ranges.single().first)
    }

    @Test
    fun aCursorMarkedAgainTellsWhatWasDeleted() = runBlocking {
        val fake = FakeHealthConnect()
        fake.changes = listOf(DeletionChange("d"))
        fake.records = listOf(run("r1", 0))

        val read = WorkoutSource(fake.client).read(Cursor.again("token-old"), now, zone, 3, now)

        assertEquals(listOf("token-old"), fake.tokens)
        assertEquals(setOf("d"), read.gone)
        assertEquals(listOf("hc:r1"), ids(read))
        assertEquals("token-new", read.cursor)
    }

    @Test
    fun aTrainingOverMidnightIsFound() = runBlocking {
        val fake = FakeHealthConnect()
        // 23:30 to 00:30 in Berlin; the window is 1.11. alone.
        fake.records = listOf(training("n", "", "2026-10-31T22:30:00Z", "2026-10-31T23:30:00Z"))

        val read = WorkoutSource(fake.client).read(null, null, zone, 1, now)

        assertEquals(listOf("hc:n"), ids(read))
        assertEquals(setOf(LocalDate.parse("2026-10-31"), LocalDate.parse("2026-11-01")), read.days["n"])
    }

    @Test
    fun aTrainingWaitsUntilSettledThenGoesEvenDaysLater() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(training("t", "", "2026-11-01T10:00:00Z", "2026-11-01T11:00:00Z"))
        val source = WorkoutSource(fake.client)

        // Ended an hour ago.
        val first = source.read(null, null, zone, 1, now)
        assertEquals(emptyList<String>(), ids(first))

        val next = source.read(first.cursor, now, zone, 1, Instant.parse("2026-11-05T12:00:00Z"))
        assertEquals(listOf("hc:t"), ids(next))
    }

    @Test
    fun theFirstAppsTrainingDisplacesTheOthers() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(
            training("o", "org.example.other", "2026-11-01T07:00:00Z", "2026-11-01T08:00:00Z"),
            training("f", WorkoutMapper.FREELETICS_APP, "2026-11-01T07:05:00Z", "2026-11-01T08:05:00Z"),
        )

        val read = WorkoutSource(fake.client).read(null, null, zone, 1, now)

        assertEquals(listOf("hc:f"), ids(read))
        assertEquals(setOf("o"), read.displaced)
    }

    @Test
    fun theAppsThatWroteTrainings() = runBlocking {
        val fake = FakeHealthConnect()
        fake.records = listOf(training("o", "org.example.other", "2026-11-01T07:00:00Z", "2026-11-01T08:00:00Z"))

        val apps = WorkoutSource(fake.client).apps(Instant.parse("2026-10-01T00:00:00Z"), now)

        assertEquals(setOf("org.example.other"), apps)
    }

    @Test
    fun activeEnergyOnlyOnceAllowed() = runBlocking {
        val fake = FakeHealthConnect()
        val r = run("r1", 0)
        fake.records = listOf(r, ActiveCaloriesBurnedRecord(r.startTime, null, r.endTime, null, Energy.kilocalories(312.0), Metadata.manualEntryWithId("k")))

        // Reading a kind not allowed throws and would take the training with it.
        val without = WorkoutSource(fake.client).read(null, null, zone, 3, now)
        assertTrue(ActiveCaloriesBurnedRecord::class !in fake.reads)
        assertFalse(without.entries.getValue("r1").has("totalEnergyKcal"))

        val with = WorkoutSource(fake.client, allowed = WorkoutSource.OPTIONAL_STATS).read(null, null, zone, 3, now)
        assertEquals(312.0, with.entries.getValue("r1").getDouble("totalEnergyKcal"), 0.001)
    }

    @Test
    fun totalEnergyOnlyOnceAllowed() = runBlocking {
        val fake = FakeHealthConnect()
        val r = run("r1", 0)
        fake.records = listOf(r, TotalCaloriesBurnedRecord(r.startTime, null, r.endTime, null, Energy.kilocalories(350.0), Metadata.manualEntryWithId("k")))

        val without = WorkoutSource(fake.client, allowed = setOf(ActiveCaloriesBurnedRecord::class)).read(null, null, zone, 3, now)
        assertTrue(TotalCaloriesBurnedRecord::class !in fake.reads)
        assertFalse(without.entries.getValue("r1").has("totalEnergyKcal"))

        // The training may have active ones the phone cannot see.
        val alone = WorkoutSource(fake.client, allowed = setOf(TotalCaloriesBurnedRecord::class)).read(null, null, zone, 3, now)
        assertFalse(alone.entries.getValue("r1").has("totalEnergyKcal"))

        val with = WorkoutSource(fake.client, allowed = WorkoutSource.OPTIONAL_STATS).read(null, null, zone, 3, now)
        assertEquals(350.0, with.entries.getValue("r1").getDouble("totalEnergyKcal"), 0.001)
    }
}
