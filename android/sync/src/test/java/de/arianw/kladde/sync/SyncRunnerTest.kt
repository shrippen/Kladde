package de.arianw.kladde.sync

import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

/** A whole run: what the sources read is queued, sent and reported. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class SyncRunnerTest {

    private val now = Instant.parse("2026-11-01T12:00:00Z")

    @Test
    fun aFailingWorkoutReadHoldsNoMeasurementsBack() = runBlocking {
        val store = emptyStore()
        val steps = Sample(Kind.STEPS, "s1", "p", Instant.parse("2026-11-01T08:00:00Z"), Instant.parse("2026-11-01T08:10:00Z"), 300.0)
        val status = SyncRunner(store, { _, _, _ -> Response(0, "offline") }, ZoneId.of("UTC")).run({ _, _, _ ->
            DayTotalSource.Read(listOf(steps), "token-1", emptyMap())
        }, Trigger.MANUAL, now) { _, _, _, _ -> throw SecurityException("READ_EXERCISE") }

        assertEquals("token-1", store.cursor())
        assertNull(store.cursor(Stream.WORKOUTS))
        assertEquals(1, store.pendingCount())
        assertEquals("sync.permission|READ_EXERCISE", status.lastError)
    }

    @Test
    fun aFailingSourceIsReportedAndTheQueueStillGoes() = runBlocking {
        val store = emptyStore()
        store.enqueue(Batches.make(entries(2), Trigger.MANUAL), "t0", emptyMap(), emptyMap())
        val status = SyncRunner(store, { _, _, _ -> ok(2) }, ZoneId.of("UTC")).run({ _, _, _ ->
            throw IllegalStateException("rate limited")
        }, Trigger.MANUAL, now)

        assertEquals("t0", store.cursor())
        assertEquals(0, store.pendingCount())
        assertEquals("sync.health_connect|IllegalStateException: rate limited", status.lastError)
        assertNull(status.lastSuccess)
    }

    @Test
    fun aRunQueuesWithTheCursorAndRecordsStatus() = runBlocking {
        val store = emptyStore()
        val zone = ZoneId.of("Europe/Berlin")
        val day = LocalDate.of(2026, 11, 1)
        val steps = Sample(Kind.STEPS, "s1", "p", Instant.parse("2026-11-01T08:00:00Z"), Instant.parse("2026-11-01T08:10:00Z"), 300.0)

        val status = SyncRunner(store, { _, _, _ -> Response(0, "offline") }, zone).run({ cursor, _, _ ->
            assertNull(cursor)
            DayTotalSource.Read(listOf(steps), "token-1", mapOf("s1" to setOf(day)))
        }, Trigger.MANUAL, now)

        // Offline: the data stays queued, the cursor moved with it, nothing is lost.
        assertEquals("token-1", store.cursor())
        assertEquals(1, store.pendingCount())
        assertEquals(setOf(day), store.daysOf("s1"))
        assertEquals(now, status.lastRun)
        assertNull(status.lastSuccess)
        assertEquals("sync.offline", status.lastError)
    }

    @Test
    fun aKindThatFellSilentIsNamed() {
        val seen = mapOf(
            Kind.SLEEP_STAGE to Instant.parse("2026-11-01T06:00:00Z"),
            Kind.STEPS to Instant.parse("2026-10-29T20:00:00Z"),
            Kind.HEART_RATE to Instant.parse("2026-10-31T20:00:00Z"),
            Kind.WEIGHT to Instant.parse("2026-10-20T07:00:00Z"), // a scale, now and then
        )
        assertEquals(setOf(Kind.STEPS), SyncRunner.silentKinds(seen))
        assertEquals(emptySet<Kind>(), SyncRunner.silentKinds(emptyMap()))
    }

    /** What the status page says of each kind (LF-24). */
    @Test
    fun theStatusIsByKind() = runBlocking {
        val store = emptyStore()
        val t = Instant.parse("2026-11-01T06:30:00Z")
        val steps = Sample(Kind.STEPS, "s1", "p", t, t.plusSeconds(600), 300.0)
        val pressure = listOf(Sample(Kind.BLOOD_PRESSURE_SYSTOLIC, "b1", "p", t, t, 128.0), Sample(Kind.BLOOD_PRESSURE_DIASTOLIC, "b1", "p", t, t, 82.0))
        val training = JSONObject().put("externalId", "w1").put("endedAt", t.toString())
        suspend fun run(answer: Response) = SyncRunner(store, { _, _, _ -> answer }, ZoneId.of("UTC")).run({ _, _, _ ->
            DayTotalSource.Read(listOf(steps), "t1", emptyMap())
        }, Trigger.MANUAL, now, readings = { _, _, _ -> ReadingSource.Read(pressure, "r1") },
            sleep = { _, _, _, _ -> throw IllegalStateException("busy") },
            workouts = { _, _, _, _ -> WorkoutSource.Read(mapOf("w1" to training), "w1") })
        fun lines() = KladdeSync.kindsJson(store).let { all -> (0 until all.length()).map { all.getJSONObject(it) } }
            .map { "${it.getString("kind")} ${it.getInt("waiting")} ${it.opt("error")}" }

        run(Response(0, "offline"))
        // No night came yet: its failed source is the error of the run, not a line here.
        assertEquals(listOf("steps 1 null", "workouts 1 null", "bloodPressure 2 null"), lines())
        assertEquals("sync.health_connect|IllegalStateException: busy", store.status().errors[Topic.SLEEP])

        // Refused for good: the error stands at the kind it names.
        while (store.pendingCount() > 0) {
            store.done(store.next(now.plus(Duration.ofHours(1)))!!.batch.key)
        }
        store.enqueue(Batches.make(Mapper.map(pressure + steps, ZoneId.of("UTC")).entries, Trigger.MANUAL), null, emptyMap(), emptyMap())
        val refused = Uploader(store) { _, body, _ ->
            if (JSONObject(body).getJSONArray("entries").length() == 3) {
                Response(422, """{"details":{"issues":[{"path":"entries.0.value"}]}}""")
            } else {
                ok(2)
            }
        }.flush(now).refused
        assertEquals(mapOf(Topic.BLOOD_PRESSURE to "sync.http|422|"), refused)
    }

    /** Dropped for good: said until the kind comes through again, not only until the next run. */
    @Test
    fun aRefusalStaysUntilTheKindComesThrough() = runBlocking {
        val store = emptyStore()
        val t = Instant.parse("2026-11-01T06:30:00Z")
        suspend fun run(weights: List<Double>, answer: Response): Any? {
            SyncRunner(store, { _, _, _ -> answer }, ZoneId.of("UTC")).run({ _, _, _ ->
                DayTotalSource.Read(emptyList(), "t1", emptyMap())
            }, Trigger.MANUAL, now, readings = { _, _, _ ->
                ReadingSource.Read(weights.map { Sample(Kind.WEIGHT, "w$it", "p", t, t, it) }, "r1")
            })
            return KladdeSync.kindsJson(store).getJSONObject(0).opt("error")
        }

        assertEquals("sync.http|422|", run(listOf(700.0), Response(422, "{}")))
        assertEquals("sync.http|422|", run(emptyList(), ok(0)))
        assertEquals(JSONObject.NULL, run(listOf(70.0), ok(1)))
    }

    /** Asked to read everything again while a run reads: that run must not save its place over it. */
    @Test
    fun readingAgainHoldsAgainstARunUnderWay() = runBlocking {
        val store = emptyStore()
        val cursors = mutableListOf<String?>()
        val stood = listOf("days", "readings", "sleep", "workouts")
        suspend fun run(during: () -> Unit) = SyncRunner(store, { _, _, _ -> ok(0) }, ZoneId.of("UTC")).run({ cursor, _, _ ->
            cursors += cursor
            during()
            DayTotalSource.Read(emptyList(), "days", emptyMap())
        }, Trigger.MANUAL, now, readings = { cursor, _, _ -> cursors += cursor; ReadingSource.Read(emptyList(), "readings") },
            sleep = { cursor, _, _, _ -> cursors += cursor; SleepSource.Read(emptyList(), "sleep") },
            workouts = { cursor, _, _, _ -> cursors += cursor; WorkoutSource.Read(emptyMap(), "workouts") })

        run { store.resetCursor() }
        run { }
        assertEquals(List<String?>(4) { null } + stood.map(Cursor::again), cursors)
        run { }
        assertEquals(stood, cursors.drop(8))
    }

    @Test
    fun everyKindHasALine() {
        assertEquals(Kind.entries.toSet(), Topic.entries.flatMap { it.kinds }.toSet())
    }

    @Test
    fun readingsAreQueuedWithTheirOwnCursor() = runBlocking {
        val store = emptyStore()
        val t = Instant.parse("2026-11-01T06:30:00Z")
        val weight = Sample(Kind.WEIGHT, "w1", "org.example.scale", t, t, 72.4)
        SyncRunner(store, { _, _, _ -> Response(0, "offline") }, ZoneId.of("UTC")).run({ _, _, _ ->
            DayTotalSource.Read(emptyList(), "token-1", emptyMap())
        }, Trigger.MANUAL, now, readings = { cursor, _, _ ->
            assertNull(cursor)
            ReadingSource.Read(listOf(weight), "Weight|r1")
        })

        assertEquals("Weight|r1", store.cursor(Stream.READINGS))
        assertEquals(1, store.pendingCount())
        assertEquals(t, store.lastSeen()[Kind.WEIGHT])
    }

    @Test
    fun sleepIsQueuedWithItsOwnCursor() = runBlocking {
        val store = emptyStore()
        val stage = Sample(Kind.SLEEP_STAGE, "n1", RecordSamples.PEBBLE_APP, Instant.parse("2026-11-01T01:00:00Z"), Instant.parse("2026-11-01T02:00:00Z"), 5.0)
        SyncRunner(store, { _, _, _ -> Response(0, "offline") }, ZoneId.of("UTC")).run({ _, _, _ ->
            DayTotalSource.Read(emptyList(), "token-1", emptyMap())
        }, Trigger.MANUAL, now, sleep = { cursor, since, _, _ ->
            assertNull(cursor)
            assertNull(since)
            SleepSource.Read(listOf(stage), "sleep-1")
        })

        assertEquals("sleep-1", store.cursor(Stream.SLEEP))
        assertEquals(now, store.readAt(Stream.SLEEP))
        assertEquals(1, store.pendingCount())
    }

    @Test
    fun aFailingSleepReadHoldsNoOtherKindBack() = runBlocking {
        val store = emptyStore()
        val t = Instant.parse("2026-11-01T06:30:00Z")
        val weight = Sample(Kind.WEIGHT, "w1", "org.example.scale", t, t, 72.4)
        val status = SyncRunner(store, { _, _, _ -> Response(0, "offline") }, ZoneId.of("UTC")).run({ _, _, _ ->
            DayTotalSource.Read(emptyList(), "token-1", emptyMap())
        }, Trigger.MANUAL, now, readings = { _, _, _ ->
            ReadingSource.Read(listOf(weight), "Weight|r1")
        }, sleep = { _, _, _, _ ->
            throw SecurityException("READ_SLEEP")
        }, workouts = { _, _, _, _ ->
            WorkoutSource.Read(emptyMap(), "workouts-1")
        })

        assertNull(store.cursor(Stream.SLEEP))
        assertEquals("Weight|r1", store.cursor(Stream.READINGS))
        assertEquals("workouts-1", store.cursor(Stream.WORKOUTS))
        assertEquals("sync.permission|READ_SLEEP", status.lastError)
    }
}
