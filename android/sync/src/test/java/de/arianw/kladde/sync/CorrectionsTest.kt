package de.arianw.kladde.sync

import android.content.Context
import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.BloodPressureRecord
import androidx.health.connect.client.records.BodyFatRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Mass
import androidx.health.connect.client.units.Pressure
import androidx.test.core.app.ApplicationProvider
import kotlinx.coroutines.runBlocking
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.time.Instant
import java.time.ZoneId
import kotlin.reflect.KClass

/**
 * What is changed or deleted in Health Connect is changed or deleted in HealthLog after the
 * next run (LF-12), from the sources to the server.
 */
abstract class CorrectionsTest {

    abstract fun newStore(): QueueStore

    private val zone = ZoneId.of("UTC")
    private val phone = FakeHealthConnect()
    private val server = FakeHealthLog()
    private var now = at("04T12:00")
    private var types: Set<KClass<out Record>> = setOf(WeightRecord::class, BloodPressureRecord::class)

    private val store: QueueStore by lazy(::newStore)

    /** e.g. "04T07:00" in March 2001. */
    private fun at(time: String): Instant = Instant.parse("2001-03-$time:00Z")

    private fun weight(id: String, time: String, kg: Double) =
        WeightRecord(at(time), null, Mass.kilograms(kg), Metadata.manualEntryWithId(id))

    private fun night(id: String, vararg stages: Triple<String, String, Int>) = SleepSessionRecord(
        at(stages.first().first), null, at(stages.last().second), null, Metadata.manualEntryWithId(id),
        stages = stages.map { (from, to, stage) -> SleepSessionRecord.Stage(at(from), at(to), stage) },
    )

    private fun training(id: String, from: String, to: String) =
        ExerciseSessionRecord(at(from), null, at(to), null, Metadata.manualEntryWithId(id), ExerciseSessionRecord.EXERCISE_TYPE_RUNNING)

    /** One run an hour later: the phone holds what it held, with [changed] and without [deleted]. */
    private fun sync(vararg changed: Record, deleted: List<String> = emptyList()) = runBlocking {
        val ids = changed.map { it.metadata.id } + deleted
        phone.records = phone.records.filter { it.metadata.id !in ids } + changed
        phone.changes = deleted.map { DeletionChange(it) } + changed.map<Record, Change> { UpsertionChange(it) }
        run()
        phone.changes = emptyList()
    }

    private suspend fun run(from: QueueStore = store) {
        now = now.plusSeconds(3600)
        val totals = DayTotalSource(phone.client, setOf(StepsRecord::class, HeartRateRecord::class))
        SyncRunner(from, server, zone).run(
            { cursor, z, n -> totals.read(cursor, z, DAYS, from::daysOf, n) }, Trigger.BACKGROUND, now,
            readings = { cursor, z, n ->
                // The fake tells every token everything; this one covers readings only.
                phone.changes = phone.changes.filter { (it as? UpsertionChange)?.record !is StepsRecord && (it as? UpsertionChange)?.record !is HeartRateRecord }
                ReadingSource(phone.client, types).read(cursor, z, DAYS, n)
            },
            sleep = { cursor, since, z, n -> SleepSource(phone.client).read(cursor, since, z, DAYS, n, from::daysOf) },
            workouts = { cursor, since, z, n -> WorkoutSource(phone.client).read(cursor, since, z, DAYS, n, from::daysOf) },
        )
    }

    // Single readings

    @Test
    fun aCorrectedValueReplacesTheOldOne() {
        sync(weight("a", "04T07:00", 72.4))
        sync(weight("a", "04T07:00", 71.9))
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aTimeMovedAndMovedBack() {
        sync(weight("a", "04T07:00", 72.4))
        sync(weight("a", "04T08:00", 72.4))
        assertEquals(listOf("72.4 at 2001-03-04T08:00:00.000Z"), server.values)
        sync(weight("a", "04T07:00", 72.4))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
        sync(weight("a", "04T08:00", 72.4))
        assertEquals(listOf("72.4 at 2001-03-04T08:00:00.000Z"), server.values)
    }

    @Test
    fun twoTimesSwappedAndSwappedBack() {
        val before = arrayOf(weight("a", "04T07:00", 72.0), weight("b", "04T08:00", 71.0))
        sync(*before)
        sync(weight("a", "04T08:00", 72.0), weight("b", "04T07:00", 71.0))
        assertEquals(listOf("71.0 at 2001-03-04T07:00:00.000Z", "72.0 at 2001-03-04T08:00:00.000Z"), server.values)
        sync(*before)
        assertEquals(listOf("71.0 at 2001-03-04T08:00:00.000Z", "72.0 at 2001-03-04T07:00:00.000Z"), server.values)
        assertEquals(emptyList<String>(), server.refused)
    }

    @Test
    fun aRowShiftedByItsOwnDistance() {
        sync(weight("a", "04T07:00", 70.0), weight("b", "04T08:00", 71.0), weight("c", "04T09:00", 72.0))
        sync(weight("a", "04T08:00", 70.0), weight("b", "04T09:00", 71.0), weight("c", "04T10:00", 72.0))
        assertEquals(listOf("70.0 at 2001-03-04T08:00:00.000Z", "71.0 at 2001-03-04T09:00:00.000Z", "72.0 at 2001-03-04T10:00:00.000Z"), server.values)
        assertEquals(emptyList<String>(), server.refused)
    }

    @Test
    fun aDeletedReadingGoes() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T08:00", 72.0))
        sync(deleted = listOf("a"))
        assertEquals(listOf("72.0 at 2001-03-04T08:00:00.000Z"), server.values)
    }

    @Test
    fun aReadingCreatedAnewAtTheSameTime() {
        sync(weight("a", "04T07:00", 72.4))
        sync(weight("b", "04T07:00", 71.9), deleted = listOf("a"))
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun bloodPressureChangesAsAPair() {
        fun pressure(systolic: Double) = BloodPressureRecord(at("04T07:00"), null, Metadata.manualEntryWithId("p"),
            Pressure.millimetersOfMercury(systolic), Pressure.millimetersOfMercury(80.0))
        sync(pressure(120.0))
        sync(pressure(130.0))
        assertEquals(listOf("130.0 at 2001-03-04T07:00:00.000Z", "80.0 at 2001-03-04T07:00:00.000Z"), server.values)
        sync(deleted = listOf("p"))
        assertEquals(emptyList<String>(), server.values)
    }

    @Test
    fun aReadingWrittenAnewUnchangedStaysDeleted() {
        sync(weight("a", "04T07:00", 72.4))
        server.personDeletesAll()
        sync(weight("a", "04T07:00", 72.4))
        assertEquals(emptyList<String>(), server.values)
    }

    @Test
    fun aCorrectionWaitsBehindTheFirstWrite() {
        server.online = false
        sync(weight("a", "04T07:00", 72.4))
        sync(weight("a", "04T07:00", 71.9))
        server.online = true
        now = at("05T12:00")
        sync()
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aMissingReadingIsNotADeletedOne() {
        sync(weight("a", "04T07:00", 72.4))
        // A new phone: nothing in Health Connect, nothing known.
        phone.records = emptyList()
        runBlocking { run(MemoryStore()) }
        store.resetCursor()
        sync()
        assertEquals(1, server.values.size)
    }

    @Test
    fun aDeletionIsFoundWhenTheKindsChange() {
        sync(weight("a", "04T07:00", 72.4))
        types = types + BodyFatRecord::class
        sync(deleted = listOf("a"))
        assertEquals(emptyList<String>(), server.values)
    }

    @Test
    fun aKindTakenBackDeletesNothing() {
        sync(weight("a", "04T07:00", 72.4))
        types = setOf(BodyFatRecord::class)
        phone.changesDenied = true
        sync()
        assertEquals(1, server.values.size)
        assertTrue(store.cursor(Stream.READINGS)!!.startsWith("BodyFatRecord|"))
    }

    @Test
    fun aDeletionIsFoundWhenEverythingIsReadAgain() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T08:00", 72.0))
        store.resetCursor()
        sync(weight("b", "04T08:00", 71.5), deleted = listOf("a"))
        assertEquals(listOf("71.5 at 2001-03-04T08:00:00.000Z"), server.values)
    }

    @Test
    fun aReadingSentBeforeThePhoneKeptCount() {
        // 0.2 sent it; the server holds it under its plain id.
        val old = Mapper.map(RecordSamples.samplesOf(weight("a", "04T07:00", 72.4)), zone)
        server.postBatch(Target.MEASUREMENTS, Batches.make(old.entries, Trigger.MANUAL).single().body, "k")
        store.enqueue(Stream.READINGS, emptyList(), Cursor.again("WeightRecord|old"), now, emptyMap())
        sync(weight("a", "04T07:00", 71.9))
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    // Sleep

    private val light = 4
    private val deep = 5

    @Test
    fun aNightWithOtherStages() {
        val before = night("n", Triple("03T23:00", "04T01:00", light), Triple("04T01:00", "04T05:00", deep))
        sync(before)
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z", "4 2001-03-04T01:00:00.000Z"), server.stages)

        sync(night("n", Triple("03T23:00", "04T02:00", light), Triple("04T02:00", "04T05:00", light)))
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z", "3 2001-03-04T02:00:00.000Z"), server.stages)

        sync(before)
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z", "4 2001-03-04T01:00:00.000Z"), server.stages)
        assertEquals(emptyList<String>(), server.refused)
    }

    @Test
    fun aDeletedNightGoes() {
        sync(night("n", Triple("03T23:00", "04T05:00", light)))
        sync(deleted = listOf("n"))
        assertEquals(emptyList<String>(), server.stages)
    }

    @Test
    fun aDeletedNightLeavesTheNextOne() {
        sync(night("n", Triple("03T23:00", "04T02:00", light)), night("m", Triple("04T02:30", "04T05:00", light)))
        sync(deleted = listOf("n"))
        assertEquals(listOf("3 2001-03-04T02:30:00.000Z"), server.stages)
    }

    // Trainings

    @Test
    fun aTrainingMadeLongerAndDeleted() {
        sync(training("t", "04T07:00", "04T07:30"))
        sync(training("t", "04T07:00", "04T08:00"))
        assertEquals(mapOf("hc:t" to "2001-03-04T08:00:00Z"), server.sessions)
        sync(deleted = listOf("t"))
        assertEquals(emptyMap<String, String>(), server.sessions)
    }

    @Test
    fun aSectionBeforeTheFirstTakesTheTrainingOver() {
        sync(training("t", "04T07:00", "04T07:30"))
        sync(training("warmup", "04T06:45", "04T06:58"))
        assertEquals(mapOf("hc:warmup" to "2001-03-04T07:30:00Z"), server.sessions)
        sync(deleted = listOf("warmup"))
        assertEquals(mapOf("hc:t" to "2001-03-04T07:30:00Z"), server.sessions)
    }

    // Day totals and heart rate

    private fun steps(id: String, from: String) =
        StepsRecord(at(from), null, at(from).plusSeconds(600), null, 500, Metadata.manualEntryWithId(id))

    @Test
    fun aDayWithoutItsOnlyStepsGoes() {
        phone.longs = mapOf(StepsRecord.COUNT_TOTAL.metricKey to 500L)
        sync(steps("s", "03T10:00"))
        assertTrue("stats:${Mapper.STEPS_ID}:2001-03-03" in server.ids)

        phone.longs = emptyMap()
        sync(deleted = listOf("s"))
        assertTrue("stats:${Mapper.STEPS_ID}:2001-03-03" !in server.ids)
        // Nothing was deleted on this day; its total is only not to be seen any more.
        assertTrue("stats:${Mapper.STEPS_ID}:2001-03-04" in server.ids)

        phone.longs = mapOf(StepsRecord.COUNT_TOTAL.metricKey to 700L)
        sync(steps("s2", "03T10:00"))
        assertTrue("700.0 at 2001-03-03T00:00:00.000Z" in server.values)
    }

    @Test
    fun aHeartRateBucketWithoutBeatsGoes() {
        fun pulse(vararg times: String) = HeartRateRecord(at(times.first()), null, at(times.last()).plusSeconds(1), null,
            times.map { HeartRateRecord.Sample(at(it), 60) }, Metadata.manualEntryWithId("h"))
        phone.buckets = mapOf(at("04T07:00") to Triple(60L, 60L, 60L), at("04T07:10") to Triple(60L, 60L, 60L))
        sync(pulse("04T07:00", "04T07:10"))
        assertEquals(2, server.ids.size)

        phone.buckets = mapOf(at("04T07:00") to Triple(60L, 60L, 60L))
        sync(pulse("04T07:00"))
        assertEquals(listOf("stats:${Mapper.HEART_RATE_ID}:2001-03-04T07:00:00.000Z"), server.ids)
    }

    private companion object {
        const val DAYS = 3L
    }
}

class CorrectionsMemoryTest : CorrectionsTest() {
    override fun newStore(): QueueStore = MemoryStore()
}

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class CorrectionsSqliteTest : CorrectionsTest() {
    override fun newStore(): QueueStore {
        val context = ApplicationProvider.getApplicationContext<Context>()
        context.deleteDatabase(SqliteQueueStore.NAME)
        return SqliteQueueStore(context, testSeal())
    }
}
