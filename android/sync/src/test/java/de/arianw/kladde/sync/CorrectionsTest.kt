package de.arianw.kladde.sync

import android.content.Context
import androidx.health.connect.client.changes.Change
import androidx.health.connect.client.changes.DeletionChange
import androidx.health.connect.client.changes.UpsertionChange
import androidx.health.connect.client.records.ActiveCaloriesBurnedRecord
import androidx.health.connect.client.records.BloodPressureRecord
import androidx.health.connect.client.records.BodyFatRecord
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.HeartRateRecord
import androidx.health.connect.client.records.Record
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.health.connect.client.records.StepsRecord
import androidx.health.connect.client.records.WeightRecord
import androidx.health.connect.client.records.metadata.DataOrigin
import androidx.health.connect.client.records.metadata.Metadata
import androidx.health.connect.client.units.Energy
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
import java.time.Duration
import java.time.Instant
import java.time.ZoneId
import kotlin.reflect.KClass

/**
 * What is changed or deleted in Health Connect is changed or deleted in HealthLog after the
 * next run (LF-12), from the sources to the server.
 */
abstract class CorrectionsTest {

    abstract fun newStore(): QueueStore

    private var zone = ZoneId.of("UTC")
    private val phone = FakeHealthConnect()
    private val server = FakeHealthLog()
    private var now = at("04T12:00")
    private var types: Set<KClass<out Record>> = setOf(WeightRecord::class, BloodPressureRecord::class)
    private var dayTypes: Set<KClass<out Record>> = setOf(StepsRecord::class, HeartRateRecord::class)
    private var days = 3L
    private var deletedRecords = emptyList<Record>()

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

    /** [record] as written by [app] (Health Connect sets that itself), last at [modified]. */
    private fun <T : Record> by(app: String, record: T, modified: String = "01T00:00"): T {
        fun put(field: String, value: Any) = Metadata::class.java.getDeclaredField(field).apply { isAccessible = true }.set(record.metadata, value)
        put("dataOrigin", DataOrigin(app))
        put("lastModifiedTime", at(modified))
        return record
    }

    /** One run an hour later: the phone holds what it held, with [changed] (told [first] or last) and without [deleted]. */
    private fun sync(vararg changed: Record, deleted: List<String> = emptyList(), first: Boolean = false) = runBlocking {
        val ids = changed.map { it.metadata.id } + deleted
        val kept = phone.records.filter { it.metadata.id !in ids }
        deletedRecords = phone.records.filter { it.metadata.id in deleted }
        phone.records = if (first) changed.toList() + kept else kept + changed
        phone.changes = deleted.map { DeletionChange(it) } + changed.map<Record, Change> { UpsertionChange(it) }
        run()
        phone.changes = emptyList()
    }

    private suspend fun run(from: QueueStore = store) {
        now = now.plusSeconds(3600)
        val totals = DayTotalSource(phone.client, dayTypes)
        val changes = phone.changes
        // A token tells only the changes of its own kinds; the fake tells all.
        fun tell(kinds: Set<KClass<out Record>>) {
            phone.changes = changes.filter { c ->
                val record = (c as? UpsertionChange)?.record ?: deletedRecords.firstOrNull { it.metadata.id == (c as? DeletionChange)?.recordId }
                record == null || kinds.any { it.isInstance(record) }
            }
        }
        SyncRunner(from, server, zone).run(
            { cursor, z, n ->
                tell(dayTypes)
                totals.read(cursor, z, days, from::daysOf, n)
            }, Trigger.BACKGROUND, now,
            readings = { cursor, z, n ->
                tell(ReadingSource.TYPES)
                ReadingSource(phone.client, types).read(cursor, z, days, n, from::sentOf)
            },
            sleep = { cursor, since, z, n ->
                tell(SleepSource.TYPES)
                SleepSource(phone.client).read(cursor, since, z, days, n, from::daysOf)
            },
            workouts = { cursor, since, z, n ->
                tell(WorkoutSource.TYPES)
                WorkoutSource(phone.client, allowed = WorkoutSource.OPTIONAL_STATS).read(cursor, since, z, days, n, from::daysOf)
            },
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

    @Test
    fun oneOfTwoReadingsAtTheSameTimeIsDeleted() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T07:00", 72.4))
        sync(deleted = listOf("a"))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun oneOfTwoReadingsAtTheSameTimeIsMoved() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T07:00", 72.4))
        sync(weight("a", "04T08:00", 72.4))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z", "72.4 at 2001-03-04T08:00:00.000Z"), server.values)
    }

    @Test
    fun aCorrectionBesideAReadingAtTheSameTime() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T07:00", 72.4))
        sync(weight("a", "04T07:00", 71.9), first = true)
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun manyDeletionsTakeFewReads() {
        // Health Connect allows 1000 reads in 15 minutes. Two apps, one weighing a day.
        days = 60
        val ours = (0L..49L).map { day ->
            WeightRecord(at("04T07:00").minusSeconds(day * 86_400), null, Mass.kilograms(72.4), Metadata.manualEntryWithId("a$day"))
        }
        val theirs = ours.map { WeightRecord(it.time, null, it.weight, Metadata.manualEntryWithId("b" + it.metadata.id)) }
        sync(*(ours + theirs).toTypedArray())
        phone.reads.clear()

        sync(deleted = ours.map { it.metadata.id })
        assertEquals(50, server.values.size)
        assertEquals(1, phone.reads.count { it == WeightRecord::class })
    }

    @Test
    fun aReadingDeletedInHealthLogStaysSoWhenAnotherOfItsDayChanges() {
        sync(weight("a", "04T07:00", 72.4), weight("b", "04T07:00", 72.4), weight("c", "04T09:00", 72.0))
        server.personDeletes("hc:a")
        sync(weight("c", "04T09:00", 71.0))
        assertEquals(listOf("71.0 at 2001-03-04T09:00:00.000Z"), server.values)
    }

    @Test
    fun oneOfTwoReadingsGoesAfterAJourneyEast() {
        zone = ZoneId.of("Europe/Berlin")
        sync(weight("a", "03T22:30", 72.4), weight("b", "03T22:30", 72.4))
        zone = ZoneId.of("Asia/Tokyo")
        sync(deleted = listOf("a"))
        assertEquals(listOf("72.4 at 2001-03-03T22:30:00.000Z"), server.values)
    }

    @Test
    fun aReadingFromBeforeTheWindowAfterTheWindowGrew() {
        val old = Mapper.map(RecordSamples.samplesOf(weight("a", "01T07:00", 72.4)), zone)
        server.postBatch(Target.MEASUREMENTS, Batches.make(old.entries, Trigger.MANUAL).single().body, "k")
        sync()
        days = 30
        sync(weight("a", "01T07:00", 71.9))
        assertEquals(listOf("71.9 at 2001-03-01T07:00:00.000Z"), server.values)
    }

    @Test
    fun aServerTooOldGetsNothing() {
        server.version = "1.48.2"
        sync(weight("a", "04T07:00", 72.4), training("t", "04T07:00", "04T07:30"))
        assertEquals(emptyList<String>(), server.values)
        assertEquals("HealthLog 1.48.2 is too old, 1.50 or newer is needed; what was read waits here", store.status().lastError)

        server.version = "1.50.0"
        sync()
        assertEquals(1, server.values.size)
        assertEquals(1, server.sessions.size)
    }

    // Two apps (LF-15); the order: SCALE, then COPY

    private fun ofScale(time: String, kg: Double = 72.4) = by(SCALE, weight("scale", time, kg))

    /** The same weighing, passed on by another app 20 seconds late. */
    private fun ofCopy(time: String, kg: Double = 72.4) =
        by(COPY, WeightRecord(at(time).plusSeconds(20), null, Mass.kilograms(kg), Metadata.manualEntryWithId("copy")))

    @Test
    fun aWeighingOfTwoAppsCountsOnce() {
        sync(ofCopy("04T07:00"), ofScale("04T07:00"))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun theFirstAppsWeighingReplacesTheOtherOneSentBefore() {
        sync(ofCopy("04T07:00", 72.0))
        assertEquals(listOf("72.0 at 2001-03-04T07:00:20.000Z"), server.values)
        sync(ofScale("04T07:00"))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
        sync(ofCopy("04T07:00", 72.1))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun theOtherAppsWeighingComesBackWhenTheFirstGoes() {
        sync(ofCopy("04T07:00", 72.0), ofScale("04T07:00"))
        sync(deleted = listOf("scale"))
        assertEquals(listOf("72.0 at 2001-03-04T07:00:20.000Z"), server.values)
        sync(ofScale("04T07:00"))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
        sync(ofScale("04T09:00"))
        assertEquals(listOf("72.0 at 2001-03-04T07:00:20.000Z", "72.4 at 2001-03-04T09:00:00.000Z"), server.values)
    }

    @Test
    fun twoWeighingsMinutesApartAreTwo() {
        sync(ofCopy("04T07:05"), ofScale("04T07:00"))
        assertEquals(2, server.values.size)
    }

    @Test
    fun aWeighingOfTwoAppsSentBeforeThePhoneKeptCount() {
        val old = Mapper.map(listOf(ofCopy("04T07:00"), ofScale("04T07:00")).flatMap(RecordSamples::samplesOf), zone)
        server.postBatch(Target.MEASUREMENTS, Batches.make(old.entries, Trigger.MANUAL).single().body, "k")
        assertEquals(2, server.values.size)
        sync(ofCopy("04T07:00"), ofScale("04T07:00"))
        assertEquals(listOf("72.4 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    @Test
    fun aCorrectionBesideAnotherReadingOfTheAppOutlivesReadingAgain() {
        sync(by(SCALE, weight("a", "04T07:00", 72.4)), by(SCALE, weight("b", "04T07:00", 72.4)))
        sync(by(SCALE, weight("a", "04T07:00", 71.9), modified = "04T10:00"), first = true)
        store.resetCursor()
        sync()
        assertEquals(listOf("71.9 at 2001-03-04T07:00:00.000Z"), server.values)
    }

    // Three apps, in this order: a.app, b.app, c.app

    private fun reading(app: String, time: String, seconds: Long, kg: Double, id: String = app) =
        by("$app.app", WeightRecord(at(time).plusSeconds(seconds), null, Mass.kilograms(kg), Metadata.manualEntryWithId(id)))

    @Test
    fun aReadingFreedByADisplacedOneIsSent() {
        sync(reading("b", "04T07:00", 50, 72.0), reading("c", "04T07:01", 40, 73.0))
        assertEquals(listOf("72.0 at 2001-03-04T07:00:50.000Z"), server.values)
        sync(reading("a", "04T07:00", 0, 71.0))
        assertEquals(listOf("71.0 at 2001-03-04T07:00:00.000Z", "73.0 at 2001-03-04T07:01:40.000Z"), server.values)
        sync(deleted = listOf("a"))
        assertEquals(listOf("72.0 at 2001-03-04T07:00:50.000Z"), server.values)
    }

    /** [held] is sent; then the window of three days, from 2 March, is read anew with [more]. */
    private fun readAnewWith(held: Record, vararg more: Record) {
        days = 30
        sync(held)
        days = 3
        store.resetCursor()
        phone.records += more
        sync()
    }

    @Test
    fun aReadingBeforeTheWindowGoesOnlyWithAllThatReplacesIt() {
        readAnewWith(reading("b", "02T00:00", -20, 72.0), reading("a", "02T00:00", -70, 71.0), reading("d", "02T00:00", 10, 74.0))
        assertEquals(listOf("71.0 at 2001-03-01T23:58:50.000Z", "74.0 at 2001-03-02T00:00:10.000Z"), server.values)
    }

    @Test
    fun aReadingBeforeTheWindowMakesRoomForAnother() {
        readAnewWith(reading("c", "02T00:00", -30, 73.0), reading("b", "02T00:00", 10, 72.0), reading("d", "02T00:00", -90, 74.0))
        assertEquals(listOf("72.0 at 2001-03-02T00:00:10.000Z", "74.0 at 2001-03-01T23:58:30.000Z"), server.values)
    }

    @Test
    fun aLongRowBeforeTheWindowIsDecidedWhole() {
        readAnewWith(
            reading("b", "02T00:00", -140, 72.0),
            reading("c", "02T00:00", -190, 73.0),
            reading("a", "02T00:00", 10, 71.0),
            reading("a", "02T00:00", -90, 71.5, id = "a2"),
            reading("b", "02T00:00", -40, 72.5, id = "b2"),
        )
        assertEquals(listOf("71.0 at 2001-03-02T00:00:10.000Z", "71.5 at 2001-03-01T23:58:30.000Z", "73.0 at 2001-03-01T23:56:50.000Z"), server.values)
    }

    @Test
    fun aRowBeforeTheWindowBeginsWithTheFirstReadingInIt() {
        readAnewWith(
            reading("b", "02T00:00", -10, 72.0),
            reading("c", "02T00:00", -70, 73.0),
            reading("a", "02T00:00", 40, 71.0),
            reading("a", "02T00:00", -90, 71.5, id = "a2"),
        )
        assertEquals(listOf("71.0 at 2001-03-02T00:00:40.000Z", "71.5 at 2001-03-01T23:58:30.000Z"), server.values)
    }

    @Test
    fun aReadingThatCameBackIsMovedAndMovedBack() {
        sync(ofCopy("04T07:00"))
        sync(ofCopy("04T08:00"))
        sync(ofScale("04T08:00", 71.0))
        sync(deleted = listOf("scale"))
        sync(ofCopy("04T09:00"))
        sync(ofCopy("04T08:00"))
        assertEquals(emptyList<String>(), server.refused)
        assertEquals(listOf("72.4 at 2001-03-04T08:00:20.000Z"), server.values)
    }

    /** A weighing [seconds] after the start of the window of three days. */
    private fun aroundMidnight(app: String, id: String, seconds: Long) =
        by(app, WeightRecord(at("02T00:00").plusSeconds(seconds), null, Mass.kilograms(72.4), Metadata.manualEntryWithId(id)))

    @Test
    fun aWeighingAcrossTheStartOfTheWindowIsNotLost() {
        sync(aroundMidnight(SCALE, "scale", -5), aroundMidnight(COPY, "copy", 20))
        assertEquals(listOf("72.4 at 2001-03-01T23:59:55.000Z"), server.values)
    }

    @Test
    fun aCopyBeforeTheStartOfTheWindowGoes() {
        days = 30
        sync(aroundMidnight(COPY, "copy", -5))
        days = 3
        store.resetCursor()
        phone.records += aroundMidnight(SCALE, "scale", 10)
        sync()
        assertEquals(listOf("72.4 at 2001-03-02T00:00:10.000Z"), server.values)
    }

    @Test
    fun aWeighingAcrossTheStartOfTheWindowCountsOnce() {
        days = 30
        sync(aroundMidnight(SCALE, "scale", -5), ofCopy("02T00:00"))
        days = 3 // begins on 2 March
        store.resetCursor()
        sync()
        assertEquals(listOf("72.4 at 2001-03-01T23:59:55.000Z"), server.values)
    }

    @Test
    fun anOldAndANewReadingLeaveTheTimeBetweenUnread() {
        val long = Duration.ofDays(700)
        fun old(kg: Double) = WeightRecord(at("04T07:00") - long, null, Mass.kilograms(kg), Metadata.manualEntryWithId("old"))
        sync(old(72.4), weight("new", "04T07:00", 72.0))
        phone.ranges.clear()
        sync(old(71.9), deleted = listOf("new"))
        assertTrue(phone.ranges.maxOf { (from, to) -> Duration.between(from, to) } < Duration.ofDays(60))
    }

    // Sleep

    @Test
    fun aNightFreedByADisplacedOneIsSent() {
        sync(
            by(SleepSource.SLEEP_AS_ANDROID_APP, night("long", Triple("03T22:00", "04T07:00", light))),
            by(WorkoutMapper.FIT_APP, night("fit", Triple("04T00:30", "04T07:30", deep))),
        )
        assertEquals(listOf("3 2001-03-03T22:00:00.000Z"), server.stages)
        sync(by(RecordSamples.PEBBLE_APP, night("watch", Triple("03T21:30", "03T22:30", light))))
        assertEquals(listOf("3 2001-03-03T21:30:00.000Z", "4 2001-03-04T00:30:00.000Z"), server.stages)
    }

    @Test
    fun aNightWithoutAStageDisplacesNone() {
        sync(by(COPY, night("n", Triple("03T23:00", "04T05:00", light))))
        sync(by(RecordSamples.PEBBLE_APP, night("watch", Triple("03T23:10", "04T05:10", SleepSessionRecord.STAGE_TYPE_OUT_OF_BED))))
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z"), server.stages)
    }

    @Test
    fun aNightThatLosesItsStagesGoes() {
        sync(night("n", Triple("03T23:00", "04T05:00", light)))
        sync(night("n", Triple("03T23:00", "04T05:00", SleepSessionRecord.STAGE_TYPE_OUT_OF_BED)))
        assertEquals(emptyList<String>(), server.stages)
    }

    @Test
    fun aNightThatLostItsStagesGetsThemBack() {
        for (stage in listOf(light, deep, SleepSessionRecord.STAGE_TYPE_OUT_OF_BED, deep, light, deep)) {
            sync(night("n", Triple("03T23:00", "04T05:00", stage)))
        }
        assertEquals(emptyList<String>(), server.refused)
        assertEquals(listOf("4 2001-03-03T23:00:00.000Z"), server.stages)
    }

    @Test
    fun aNightOfTheFirstAppDeliveredLate() {
        sync(by(COPY, night("late", Triple("03T23:00", "04T05:00", light))))
        assertEquals(1, server.stages.size)
        sync(by(RecordSamples.PEBBLE_APP, night("watch", Triple("03T23:10", "04T05:10", deep))))
        assertEquals(listOf("4 2001-03-03T23:10:00.000Z"), server.stages)
        sync(deleted = listOf("watch"))
        assertEquals(listOf("3 2001-03-03T23:00:00.000Z"), server.stages)
    }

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

    @Test
    fun anUnchangedTrainingKeepsItsRouteAfterSigningInAgain() {
        sync(training("t", "04T07:00", "04T07:30"))
        server.routes += "hc:t"
        phone.changes = emptyList()
        runBlocking { run(MemoryStore()) }
        assertEquals(setOf("hc:t"), server.routes)
    }

    @Test
    fun lateHeartRateLeavesTheTrainingAlone() {
        sync(training("t", "04T07:00", "04T07:30"))
        server.routes += "hc:t"
        phone.records += HeartRateRecord(at("04T07:10"), null, at("04T07:11"), null,
            listOf(HeartRateRecord.Sample(at("04T07:10"), 120)), Metadata.manualEntryWithId("late"))
        store.resetCursor()
        sync()
        assertEquals(setOf("hc:t"), server.routes)
    }

    @Test
    fun energyReadSinceAnUpdateLeavesASentTrainingAlone() {
        sync(training("t", "04T07:00", "04T07:30"))
        server.routes += "hc:t"
        phone.records += ActiveCaloriesBurnedRecord(at("04T07:00"), null, at("04T07:30"), null, Energy.kilocalories(312.0), Metadata.manualEntryWithId("k"))
        store.resetCursor()
        sync()
        assertEquals(setOf("hc:t"), server.routes)
    }

    @Test
    fun aTrainingSentBeforeThePhoneKeptCount() {
        val old = training("t", "04T07:00", "04T07:30")
        val entry = WorkoutMapper.entry(SessionGroup(listOf(Session("t", "", old.exerciseType, null, old.startTime, old.endTime))), emptyList())
        server.postBatch(Target.WORKOUTS, Batches.make(listOf(entry), Trigger.MANUAL, Target.WORKOUTS).single().body, "k")
        store.enqueue(Stream.WORKOUTS, emptyList(), Cursor.again("old"), now, emptyMap())
        sync(training("t", "04T07:00", "04T08:00"))
        assertEquals(mapOf("hc:t" to "2001-03-04T08:00:00Z"), server.sessions)
    }

    @Test
    fun aTrainingOfTheFirstAppDeliveredLate() {
        sync(by(COPY, training("t", "04T07:00", "04T07:30")))
        sync(by(WorkoutMapper.FREELETICS_APP, training("f", "04T07:05", "04T07:35")))
        assertEquals(mapOf("hc:f" to "2001-03-04T07:35:00Z"), server.sessions)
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
    fun totalsOfAKindTakenBackStay() {
        phone.longs = mapOf(StepsRecord.COUNT_TOTAL.metricKey to 500L)
        fun pulse(beats: Long) = HeartRateRecord(at("04T07:00"), null, at("04T07:01"), null,
            listOf(HeartRateRecord.Sample(at("04T07:00"), beats)), Metadata.manualEntryWithId("h"))
        sync(steps("s", "04T07:00"), pulse(60))
        assertTrue("stats:${Mapper.STEPS_ID}:2001-03-04" in server.ids)

        dayTypes = setOf(HeartRateRecord::class)
        sync()
        sync(pulse(61))
        assertTrue("stats:${Mapper.STEPS_ID}:2001-03-04" in server.ids)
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
        const val SCALE = "com.example.scale"
        const val COPY = "org.example.copy"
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
