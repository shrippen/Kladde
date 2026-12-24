package de.arianw.kladde.sync

import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.BloodPressureRecord
import androidx.health.connect.client.records.BodyFatRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Mass
import androidx.health.connect.client.units.Percentage
import androidx.health.connect.client.units.Pressure
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.time.Instant
import java.time.ZoneId

/**
 * After a new sign-in the phone knows nothing of what it sent. It asks HealthLog first; where a
 * value differs, the later change counts (LF-12, LF-15).
 */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class ComparisonTest {

    private val zone = ZoneId.of("UTC")
    private val phone = FakeHealthConnect()
    private val server = FakeHealthLog()
    private var now = at("04T12:00")
    private var store: QueueStore = emptyStore()

    /** e.g. "04T07:00" in March 2001. */
    private fun at(time: String): Instant = Instant.parse("2001-03-$time:00Z")

    /** [record] as [app] wrote it, last at [modified]. */
    private fun <T : Record> at(modified: String, record: T, app: String = "a.app"): T {
        withOrigin(record.metadata, app)
        Metadata::class.java.getDeclaredField("lastModifiedTime").apply { isAccessible = true }.set(record.metadata, at(modified))
        return record
    }

    private fun weight(kg: Double) = WeightRecord(at("04T07:00"), null, Mass.kilograms(kg), Metadata.manualEntryWithId("w"))

    private fun pressure(systolic: Double) = BloodPressureRecord(at("04T07:00"), null, Metadata.manualEntryWithId("p"),
        Pressure.millimetersOfMercury(systolic), Pressure.millimetersOfMercury(80.0))

    private fun night(id: String, vararg stages: Triple<String, String, Int>) = SleepSessionRecord(
        at(stages.first().first), null, at(stages.last().second), null, Metadata.manualEntryWithId(id),
        stages = stages.map { (from, to, stage) -> SleepSessionRecord.Stage(at(from), at(to), stage) },
    )

    private fun training(id: String, to: String) = ExerciseSessionRecord(at("04T07:00"), null, at(to), null,
        Metadata.manualEntryWithId(id), ExerciseSessionRecord.EXERCISE_TYPE_RUNNING)

    /** The phone holds [records] and syncs at [time], HealthLog's clock with it. */
    private fun sync(time: String, vararg records: Record): SyncStatus = runBlocking {
        phone.records = records.toList()
        now = at(time)
        server.clock = now
        val types = setOf(WeightRecord::class, BloodPressureRecord::class, BodyFatRecord::class)
        SyncRunner(store, server, zone).run({ _, _, _ -> DayTotalSource.Read(emptyList(), null, emptyMap()) }, Trigger.BACKGROUND, now,
            readings = { cursor, z, n -> ReadingSource(phone.client, types).read(cursor, z, 3, n, store::sentOf) },
            sleep = { cursor, since, z, n -> SleepSource(phone.client).read(cursor, since, z, 3, n, store::daysOf) },
            workouts = { cursor, since, z, n -> WorkoutSource(phone.client).read(cursor, since, z, 3, n, store::daysOf) })
    }

    /** The phone tells of one [change], and holds [records] after it. */
    private fun change(time: String, change: Change, vararg records: Record) {
        phone.changes = listOf(change)
        sync(time, *records)
        phone.changes = emptyList()
    }

    private fun signInAgain() {
        (store as SqliteQueueStore).close()
        store = emptyStore()
        server.asked.clear()
    }

    private val light = 4
    private val deep = 5

    @Test
    fun aLaterValueOfThePhoneArrives() {
        sync("04T12:00", at("04T07:00", weight(72.4)))
        signInAgain()
        sync("04T16:00", at("04T15:00", weight(71.9)))
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aLaterCorrectionInHealthLogStays() {
        sync("04T12:00", at("04T07:00", weight(72.4)))
        server.clock = at("04T13:00")
        server.personEdits("hc:w", 70.0, "2001-03-04T07:05:00.000Z")
        signInAgain()
        sync("04T16:00", at("04T07:00", weight(72.4)))
        assertEquals(listOf("70.0 at 2001-03-04T07:05:00.000Z"), server.values)

        // Nor does reading the window again undo it.
        store.resetCursor()
        sync("04T17:00", at("04T07:00", weight(72.4)))
        assertEquals(listOf("70.0 at 2001-03-04T07:05:00.000Z"), server.values)
    }

    @Test
    fun aCorrectedValueIsNotSentBesideItself() {
        sync("04T12:00", at("04T07:00", weight(72.4)))
        phone.changes = listOf(UpsertionChange(at("04T12:30", weight(71.9))))
        sync("04T13:00", at("04T12:30", weight(71.9)))
        phone.changes = emptyList()
        val ids = server.ids
        assertTrue(ids.single().startsWith("hc:w:"))
        signInAgain()
        sync("04T16:00", at("04T12:30", weight(71.9)))
        assertEquals(ids, server.ids)
        // Its later correction takes the place of the one HealthLog named.
        phone.changes = listOf(UpsertionChange(at("04T16:30", weight(71.0))))
        sync("04T17:00", at("04T16:30", weight(71.0)))
        assertEquals(listOf("71.0 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun bothValuesOfABloodPressureAreDecidedTogether() {
        sync("04T12:00", at("04T07:00", pressure(120.0)))
        server.clock = at("04T13:00")
        server.personEdits("hc:p", 85.0, kind = "Diastolic")
        signInAgain()
        sync("04T16:00", at("04T07:00", pressure(120.0)))
        assertEquals(listOf("120.0 at 2001-03-04T07:00:00.000Z", "85.0 at 2001-03-04T07:00:00.000Z"), server.values)
        signInAgain()
        sync("04T18:00", at("04T17:00", pressure(130.0)))
        assertEquals(listOf("130.0 at 2001-03-04T07:00:00.000Z", "80.0 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun theLastChangeOfEitherValueOfABloodPressureCounts() {
        sync("04T12:00", at("04T07:00", pressure(120.0)))
        server.clock = at("04T13:00")
        server.personEdits("hc:p", 85.0, kind = "Diastolic")
        signInAgain()
        sync("04T16:00", at("04T12:30", pressure(130.0)))
        assertEquals(listOf("120.0 at 2001-03-04T07:00:00.000Z", "85.0 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aValueWhoseDeletionStillWaitsIsSentAgain() {
        val old = at("04T07:00", weight(72.4), "z.app")
        val first = at("04T12:30", WeightRecord(at("04T07:00"), null, Mass.kilograms(71.0), Metadata.manualEntryWithId("x")), RecordSamples.PEBBLE_APP)
        val gone = DeletionChange("x")
        sync("04T12:00", old)
        change("04T13:00", UpsertionChange(first), old, first)
        change("04T14:00", gone, old)
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)

        server.online = false
        change("04T15:00", UpsertionChange(first), old, first)
        server.online = true
        store.resetCursor()
        change("04T16:00", gone, old)
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aStageDeletedInHealthLogStaysDeleted() {
        fun sleep() = at("04T06:00", night("n", Triple("03T23:00", "04T01:00", light), Triple("04T01:00", "04T05:00", deep)))
        sync("04T12:00", sleep())
        server.personDeletes("hc:n:${at("04T01:00").toEpochMilli()}")
        signInAgain()
        sync("04T16:00", sleep())
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z"), server.stages)
    }

    @Test
    fun aPercentIsTheSameThoughSentAsAFraction() {
        fun fat() = at("04T11:00", BodyFatRecord(at("04T07:00"), null, Percentage(21.3), Metadata.manualEntryWithId("f")))
        server.clock = at("04T07:00")
        sync("04T10:00", fat())
        val ids = server.ids
        signInAgain()
        sync("04T16:00", fat())
        assertEquals(ids, server.ids)
    }

    @Test
    fun whatIsMissingOnThePhoneStays() {
        sync("04T12:00", at("04T07:00", weight(72.4)), at("04T06:00", night("n", Triple("03T23:00", "04T05:00", light))), at("04T07:30", training("t", "04T07:30")))
        signInAgain()
        sync("04T16:00")
        assertEquals(listOf("hc:n:${at("03T23:00").toEpochMilli()}", "hc:w"), server.ids)
        assertEquals(1, server.sessions.size)
    }

    @Test
    fun aNightWithOtherStagesSinceIsReplaced() {
        sync("04T12:00", at("04T06:00", night("n", Triple("03T23:00", "04T01:00", light), Triple("04T01:00", "04T05:00", deep))))
        signInAgain()
        val later = at("04T15:00", night("n", Triple("03T23:00", "04T02:00", light), Triple("04T02:00", "04T05:00", light)))
        sync("04T16:00", later)
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z", "3 2001-03-04T02:00:00.000Z"), server.stages)
    }

    @Test
    fun aNightSentBeforeMakesRoomForTheFirstApps() {
        sync("04T12:00", at("04T06:00", night("late", Triple("03T23:00", "04T05:00", light)), "z.app"))
        signInAgain()
        sync("04T16:00", at("04T06:00", night("late", Triple("03T23:00", "04T05:00", light)), "z.app"),
            at("04T15:00", night("watch", Triple("03T23:10", "04T05:10", deep)), RecordSamples.PEBBLE_APP))
        assertEquals(listOf("4 2001-03-03T23:10:00.000Z"), server.stages)
    }

    @Test
    fun aTrainingMadeLongerSinceIsReplacedAndAnotherAppsMakesRoom() {
        sync("04T12:00", at("04T07:30", training("t", "04T07:30")))
        signInAgain()
        sync("04T16:00", at("04T15:00", training("t", "04T08:00")))
        assertEquals(mapOf("hc:t" to "2001-03-04T08:00:00Z"), server.sessions)
        signInAgain()
        sync("04T17:00", at("04T15:00", training("t", "04T08:00")), at("04T16:30", training("f", "04T07:45"), WorkoutMapper.FREELETICS_APP))
        assertEquals(mapOf("hc:f" to "2001-03-04T07:45:00Z"), server.sessions)
    }

    @Test
    fun readingsAndNightsShareOneAnswerAndChangesAskNothing() {
        sync("04T12:00", at("04T07:00", weight(72.4)))
        assertEquals(1, server.asked.count { it.startsWith("/api/measurements") })
        assertEquals(1, server.asked.count { it.startsWith("/api/workouts") })
        server.asked.clear()
        sync("04T13:00", at("04T07:00", weight(72.4)))
        assertEquals(emptyList<String>(), server.asked)
    }

    @Test
    fun withoutAnAnswerNothingIsReadPast() {
        sync("04T12:00", at("04T07:00", weight(72.4)))
        signInAgain()
        server.online = false
        val status = sync("04T15:00", at("04T14:00", weight(71.9)))
        assertEquals(SyncError.OFFLINE, status.lastError)
        assertNull(store.cursor(Stream.READINGS))
        server.online = true
        sync("04T16:00", at("04T14:00", weight(71.9)))
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun trainingsGoThoughTheirPageIsSwitchedOff() {
        server.workoutsOff = true
        sync("04T12:00", at("04T07:30", training("t", "04T07:30")))
        assertEquals(1, server.sessions.size)
    }

    @Test
    fun manyLinesComePageByPage() {
        val line = { i: Int -> """{"externalId":"hc:r$i","type":"WEIGHT","value":70,"measuredAt":"2001-03-04T07:00:00.000Z","updatedAt":"2001-03-04T08:00:00.000Z","sleepStage":null}""" }
        val transport = object : Transport {
            override fun postBatch(target: Target, body: String, key: String) = error("not sent")
            override fun get(path: String): Response {
                val offset = path.substringAfter("offset=").toInt()
                val page = (offset until minOf(offset + 1000, 2500)).joinToString(",", transform = line)
                return Response(200, """{"data":{"measurements":[$page],"meta":{"total":2500}}}""")
            }
        }
        val held = HeldReader(transport).readings(at("04T00:00"))
        assertEquals(listOf("hc:r0"), held.idsOf("r0"))
        assertEquals(listOf("hc:r2499"), held.idsOf("r2499"))
    }

    @Test
    fun aPageThatIsNotHealthLogsIsNoAnswer() {
        val transport = object : Transport {
            override fun postBatch(target: Target, body: String, key: String) = error("not sent")
            override fun get(path: String) = Response(200, "<html>Welcome to the hotel</html>")
        }
        val e = runCatching { HeldReader(transport).readings(at("04T00:00")) }.exceptionOrNull()
        assertEquals(SyncError.OFFLINE, (e as NotToldException).code)
    }
}
