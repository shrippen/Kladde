package de.arianw.kladde.sync

import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.io.EOFException
import java.io.IOException
import java.security.cert.CertificateException
import java.time.Duration
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId
import javax.net.ssl.SSLHandshakeException

abstract class UploaderTest {

    protected abstract fun newStore(): QueueStore

    private val now = Instant.parse("2026-11-01T12:00:00Z")

    private fun entries(n: Int) = (0 until n).map { JSONObject().put("externalId", "e$it").put("value", it) }

    private fun ok(inserted: Int) =
        Response(200, """{"data":{"processed":$inserted,"inserted":$inserted,"updated":0,"duplicates":0,"failed":0,"skipped":[],"entries":[]},"error":null}""")

    @Test
    fun batchesSplitAtTheLimitEachWithItsOwnKey() {
        val batches = Batches.make(entries(1201), Trigger.BACKGROUND)
        assertEquals(listOf(500, 500, 201), batches.map { it.size })
        // Same body, new key: a day total back at an earlier value must not be a replay.
        val again = Batches.make(entries(1201), Trigger.BACKGROUND)[0]
        assertEquals(batches[0].body, again.body)
        assertNotEquals(batches[0].key, again.key)
        assertNotEquals(batches[0].key, batches[1].key)
        assertEquals("background", JSONObject(batches[2].body).getString("syncTrigger"))
    }

    @Test
    fun workoutBatchesGoToTheirEndpoint() {
        val batches = Batches.make(entries(150), Trigger.BACKGROUND, Target.WORKOUTS)
        assertEquals(listOf(100, 50), batches.map { it.size })
        val body = JSONObject(batches[0].body)
        assertEquals(100, body.getJSONArray("workouts").length())
        assertFalse(body.has("syncTrigger"))

        val store = newStore()
        store.enqueue(Stream.WORKOUTS, batches, "w1", now, emptyMap())
        val sent = mutableListOf<Target>()
        Uploader(store) { target, _, _ -> sent += target; ok(1) }.flush(now)
        assertEquals(listOf(Target.WORKOUTS, Target.WORKOUTS), sent)
        assertEquals(setOf(3), Uploader.invalidEntries("""{"details":{"issues":[{"path":"workouts.3.sportType"}]}}"""))
    }

    @Test
    fun aFailingWorkoutReadHoldsNoMeasurementsBack() = runBlocking {
        val store = newStore()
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
    fun uploadsInOrderAndEmptiesTheQueue() {
        val store = newStore()
        store.enqueue(Batches.make(entries(700), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val sent = mutableListOf<Int>()
        val result = Uploader(store) { _, body, _ ->
            val n = JSONObject(body).getJSONArray("entries").length()
            sent += n
            ok(n)
        }.flush(now)

        assertEquals(Uploader.Outcome.EMPTY, result.outcome)
        assertEquals(listOf(500, 200), sent)
        assertEquals(700, result.uploaded)
        assertEquals(0, store.pendingCount())
    }

    @Test
    fun networkTroubleKeepsTheBatchAndBacksOff() {
        val store = newStore()
        store.enqueue(Batches.make(entries(3), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val result = Uploader(store) { _, _, _ -> throw IOException("offline") }.flush(now)

        assertEquals(Uploader.Outcome.RETRY_LATER, result.outcome)
        assertEquals(3, store.pendingCount())
        assertNull("not due before the backoff", store.next(now))
        assertTrue(store.next(now.plus(Duration.ofMinutes(1))) != null)
        assertEquals(Duration.ofMinutes(4), Uploader.backoff(2))
        assertEquals(Duration.ofHours(6), Uploader.backoff(30))
    }

    @Test
    fun wrongTokenStopsAndKeepsTheQueue() {
        val store = newStore()
        store.enqueue(Batches.make(entries(3), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val result = Uploader(store) { _, _, _ -> Response(401, """{"meta":{"errorCode":"auth.invalid"}}""") }.flush(now)

        assertEquals(Uploader.Outcome.AUTH_FAILED, result.outcome)
        assertEquals("sync.http|401|auth.invalid", result.error)
        assertEquals(3, store.pendingCount())
    }

    @Test
    fun anUnexpectedAnswerStopsAndKeepsTheQueue() {
        // A wrong URL path or a proxy (404, 308, 400, 413) must not empty the queue.
        for (status in listOf(308, 400, 404, 413)) {
            val store = newStore()
            store.enqueue(Batches.make(entries(700), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
            var calls = 0
            val result = Uploader(store) { _, _, _ -> calls++; Response(status, "<html>not here</html>") }.flush(now)

            assertEquals(Uploader.Outcome.STOPPED, result.outcome)
            assertEquals("sync.http|$status|", result.error)
            assertEquals(1, calls)
            assertEquals(700, store.pendingCount())
        }
    }

    @Test
    fun aRefusedCertificateIsNoLostConnection() {
        val store = newStore()
        store.enqueue(Batches.make(entries(1), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        fun handshake(cause: Exception) = SSLHandshakeException("health.example.org").apply { initCause(cause) }
        val refused = Uploader(store) { _, _, _ -> throw handshake(CertificateException("expired")) }
        assertEquals("sync.certificate", refused.flush(now).error)

        // The connection broke in the middle of the handshake: Java throws the same.
        val broken = Uploader(store) { _, _, _ -> throw handshake(EOFException()) }
        assertEquals("sync.offline", broken.flush(now.plus(Uploader.LAST_RETRY)).error)
    }

    @Test
    fun noAnswerNamesNoServer() {
        // IOException texts carry the host name (NF-12): none of it reaches the status.
        val store = newStore()
        store.enqueue(Batches.make(entries(1), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val unreachable = object : Transport {
            override fun postBatch(target: Target, body: String, key: String) = ok(1)
            override fun version(): Response = throw IOException("Unable to resolve host \"health.example.org\"")
        }
        assertEquals("sync.offline", Uploader(store, unreachable).flush(now).error)
        assertEquals("sync.offline", Uploader(store) { _, _, _ -> throw IOException("health.example.org refused") }.flush(now).error)
    }

    @Test
    fun aDetailShiftsNoField() {
        // Only the last field may hold the separator: it takes the rest.
        assertEquals("sync.too_old|1.0/x|1.50", SyncError.tooOld("1.0|x", "1.50"))
        assertEquals("sync.permission|a|b", SyncError.permission("a|b"))
    }

    @Test
    fun aNewerBatchNeverOvertakesOneInBackoff() {
        // A re-posted day total overwrites: 3000 (A) arriving after 4000 (B) would stick.
        val store = newStore()
        val a = Batches.make(entries(1), Trigger.BACKGROUND)
        store.enqueue(a, "t1", emptyMap(), emptyMap())
        Uploader(store) { _, _, _ -> Response(503, "") }.flush(now)
        store.enqueue(Batches.make(entries(2), Trigger.BACKGROUND), "t2", emptyMap(), emptyMap())

        val sent = mutableListOf<String>()
        val later = now.plus(Duration.ofSeconds(30))
        val result = Uploader(store) { _, _, key -> sent += key; ok(1) }.flush(later)
        assertEquals(emptyList<String>(), sent)
        assertEquals(Uploader.Outcome.RETRY_LATER, result.outcome)
        assertEquals(Uploader.WAITING, result.error)
        assertEquals("sync.waiting", result.error)

        Uploader(store) { _, _, key -> sent += key; ok(1) }.flush(now.plus(Duration.ofMinutes(2)))
        assertEquals(a[0].key, sent.first())
        assertEquals(2, sent.size)
    }

    @Test
    fun entriesFailedOnTheServerStayQueued() {
        val store = newStore()
        store.enqueue(Batches.make(entries(3), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val bodies = mutableListOf<String>()
        val result = Uploader(store) { _, body, _ ->
            bodies += body
            Response(200, """{"data":{"processed":3,"inserted":2,"failed":1,"entries":[
                {"index":0,"status":"inserted"},{"index":1,"status":"failed"},{"index":2,"status":"inserted"}]}}""")
        }.flush(now)

        assertEquals(Uploader.Outcome.RETRY_LATER, result.outcome)
        assertEquals("sync.entries_failed|1", result.error)
        assertEquals(2, result.uploaded)
        assertEquals(1, store.pendingCount())
        assertNull("in backoff", store.next(now))
        val again = store.next(now.plus(Duration.ofMinutes(1)))!!.batch
        assertEquals("e1", JSONObject(again.body).getJSONArray("entries").getJSONObject(0).getString("externalId"))
        assertEquals(1, bodies.size)
    }

    @Test
    fun entriesTheServerKeepsFailingBackOffFurther() {
        val store = newStore()
        store.enqueue(Batches.make(entries(3), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val failing = Transport { _, _, _ ->
            Response(200, """{"data":{"entries":[{"index":0,"status":"inserted"},{"index":1,"status":"failed"},{"index":2,"status":"inserted"}]}}""")
        }
        val alwaysFailing = Transport { _, _, _ -> Response(200, """{"data":{"entries":[{"index":0,"status":"failed"}]}}""") }
        Uploader(store, failing).flush(now)
        val t1 = now.plus(Duration.ofMinutes(1))
        Uploader(store, alwaysFailing).flush(t1)
        assertEquals(2, store.next(t1.plus(Duration.ofHours(1)))!!.attempts)
        assertNull("2nd retry waits 2 min", store.next(t1.plus(Duration.ofSeconds(90))))
    }

    @Test
    fun aReplacedBatchKeepsItsPlace() {
        val store = newStore()
        val first = Batches.make(entries(2), Trigger.MANUAL)[0]
        val second = Batches.make(entries(1), Trigger.MANUAL)[0]
        store.enqueue(listOf(first, second), "t1", emptyMap(), emptyMap())

        val smaller = Batches.make(entries(1), Trigger.MANUAL)[0]
        store.replace(first.key, smaller)

        assertEquals(smaller.key, store.next(now)!!.batch.key)
        store.done(smaller.key)
        assertEquals(second.key, store.next(now)!!.batch.key)
    }

    @Test
    fun aDueTimeFromAClockAheadDoesNotBlockTheQueue() {
        val store = newStore()
        store.enqueue(Batches.make(entries(1), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val dayAhead = now.plus(Duration.ofDays(1))
        Uploader(store) { _, _, _ -> Response(503, "") }.flush(dayAhead) // the clock was a day ahead
        assertTrue("due again once the clock is back", store.next(now) != null)
        assertNull(store.next(dayAhead))
    }

    @Test
    fun anOkThatIsNotJsonStillCounts() {
        val store = newStore()
        store.enqueue(Batches.make(entries(2), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val result = Uploader(store) { _, _, _ -> Response(200, "ok") }.flush(now)

        assertEquals(Uploader.Outcome.EMPTY, result.outcome)
        assertEquals(2, result.uploaded)
    }

    @Test
    fun aFailingSourceIsReportedAndTheQueueStillGoes() = runBlocking {
        val store = newStore()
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
    fun refusedEntriesAreDroppedTheRestGoesAgain() {
        val store = newStore()
        store.enqueue(Batches.make(entries(4), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        var calls = 0
        val result = Uploader(store) { _, body, _ ->
            calls++
            val n = JSONObject(body).getJSONArray("entries").length()
            if (n == 4) {
                Response(422, """{"details":{"issues":[{"path":"entries.1.startDate"},{"path":"entries.3"}]}}""")
            } else {
                ok(n)
            }
        }.flush(now)

        assertEquals(2, calls)
        assertEquals("sync.http|422|", result.error)
        assertEquals(2, result.uploaded)
        assertEquals(0, store.pendingCount())
    }

    @Test
    fun aRefusalThatNamesNoEntryDropsTheBatchOnce() {
        val store = newStore()
        store.enqueue(Batches.make(entries(2), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        var calls = 0
        Uploader(store) { _, _, _ ->
            calls++
            // Index 7 is not in this batch: resending it unchanged would loop.
            Response(422, """{"details":{"issues":[{"path":"entries.7"}]}}""")
        }.flush(now)

        assertEquals(1, calls)
        assertEquals(0, store.pendingCount())
    }

    @Test
    fun invalidEntriesReadsOnlyEntryPaths() {
        val body = """{"details":{"issues":[{"path":"entries.2.value"},{"path":"entries"},{"path":"syncTrigger"},{"path":"entries.10"},{"path":"entriesX.1"}]}}"""
        assertEquals(setOf(2, 10), Uploader.invalidEntries(body))
        assertEquals(emptySet<Int>(), Uploader.invalidEntries("not json"))
    }

    @Test
    fun aRunQueuesWithTheCursorAndRecordsStatus() = runBlocking {
        val store = newStore()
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
        val store = newStore()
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
        val store = newStore()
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

    @Test
    fun aFailedTrainingDidNotComeThrough() {
        val store = newStore()
        val training = JSONObject().put("externalId", "w1").put("endedAt", "2026-11-01T06:30:00Z")
        store.enqueue(Batches.make(listOf(training), Trigger.MANUAL, Target.WORKOUTS), null, emptyMap(), emptyMap())
        val sent = Uploader(store) { _, _, _ -> Response(200, """{"data":{"entries":[{"index":0,"status":"failed"}]}}""") }.flush(now).sent
        assertEquals(emptySet<Topic>(), sent)
    }

    /** Asked to read everything again while a run reads: that run must not save its place over it. */
    @Test
    fun readingAgainHoldsAgainstARunUnderWay() = runBlocking {
        val store = newStore()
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
        val store = newStore()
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
        val store = newStore()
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
        val store = newStore()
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
