package de.arianw.kladde.sync

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import androidx.test.core.app.ApplicationProvider
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.io.EOFException
import java.io.IOException
import java.security.cert.CertificateException
import java.time.Duration
import java.time.Instant
import javax.net.ssl.SSLHandshakeException

/** The queue on the phone and what is sent from it. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class UploaderTest {

    private val now = Instant.parse("2026-11-01T12:00:00Z")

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

        val store = emptyStore()
        store.enqueue(Stream.WORKOUTS, batches, "w1", now, emptyMap())
        val sent = mutableListOf<Target>()
        Uploader(store) { target, _, _ -> sent += target; ok(1) }.flush(now)
        assertEquals(listOf(Target.WORKOUTS, Target.WORKOUTS), sent)
        assertEquals(setOf(3), Uploader.invalidEntries("""{"details":{"issues":[{"path":"workouts.3.sportType"}]}}"""))
    }

    @Test
    fun uploadsInOrderAndEmptiesTheQueue() {
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
            val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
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
        val store = emptyStore()
        store.enqueue(Batches.make(entries(1), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val dayAhead = now.plus(Duration.ofDays(1))
        Uploader(store) { _, _, _ -> Response(503, "") }.flush(dayAhead) // the clock was a day ahead
        assertTrue("due again once the clock is back", store.next(now) != null)
        assertNull(store.next(dayAhead))
    }

    @Test
    fun anOkThatIsNotJsonStillCounts() {
        val store = emptyStore()
        store.enqueue(Batches.make(entries(2), Trigger.MANUAL), "t1", emptyMap(), emptyMap())
        val result = Uploader(store) { _, _, _ -> Response(200, "ok") }.flush(now)

        assertEquals(Uploader.Outcome.EMPTY, result.outcome)
        assertEquals(2, result.uploaded)
    }

    @Test
    fun refusedEntriesAreDroppedTheRestGoesAgain() {
        val store = emptyStore()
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
        val store = emptyStore()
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
    fun aFailedTrainingDidNotComeThrough() {
        val store = emptyStore()
        val training = JSONObject().put("externalId", "w1").put("endedAt", "2026-11-01T06:30:00Z")
        store.enqueue(Batches.make(listOf(training), Trigger.MANUAL, Target.WORKOUTS), null, emptyMap(), emptyMap())
        val sent = Uploader(store) { _, _, _ -> Response(200, """{"data":{"entries":[{"index":0,"status":"failed"}]}}""") }.flush(now).sent
        assertEquals(emptySet<Topic>(), sent)
    }

    /**
     * The app asks for the status every two seconds of a run, which deletes batches meanwhile:
     * megabytes of them must not be read for it.
     */
    @Test
    fun theStatusReadsNoBatch() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        emptyStore().use { store ->
            store.enqueue(listOf(steps("k1")), null, emptyMap(), emptyMap())
        }
        SQLiteDatabase.openDatabase(context.getDatabasePath(SqliteQueueStore.NAME).path, null, SQLiteDatabase.OPEN_READWRITE).use {
            it.execSQL("UPDATE pending SET body = 'gone'")
        }
        val line = SqliteQueueStore(context, testSeal()).use { KladdeSync.kindsJson(it).getJSONObject(0) }
        assertEquals("steps 1", "${line.getString("kind")} ${line.getInt("waiting")}")
    }

    /** What waited before the count goes on waiting, only without its kind. */
    @Test
    fun theQueueBeforeTheCountIsKept() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        val seal = testSeal()
        context.deleteDatabase(SqliteQueueStore.NAME)
        SqliteQueueStore(context, seal).use { it.enqueue(listOf(steps("k1")), "t1", emptyMap(), emptyMap()) }
        SQLiteDatabase.openDatabase(context.getDatabasePath(SqliteQueueStore.NAME).path, null, SQLiteDatabase.OPEN_READWRITE).use {
            it.execSQL("ALTER TABLE pending RENAME TO newer")
            it.execSQL("CREATE TABLE pending (key TEXT PRIMARY KEY, body TEXT NOT NULL, size INTEGER NOT NULL, created INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, due INTEGER NOT NULL, target TEXT NOT NULL DEFAULT 'MEASUREMENTS')")
            it.execSQL("INSERT INTO pending SELECT key, body, size, created, attempts, due, target FROM newer")
            it.execSQL("DROP TABLE newer")
            it.version = 5
        }
        SqliteQueueStore(context, seal).use { store ->
            assertEquals("k1", store.next(Instant.now())?.batch?.key)
            assertEquals("t1", store.cursor())
            assertEquals(emptyMap<Topic, Int>(), store.waiting())
            store.enqueue(listOf(steps("k2")), null, emptyMap(), emptyMap())
            assertEquals(mapOf(Topic.STEPS to 1), store.waiting())
        }
    }

    private fun steps(key: String): Batch {
        val entry = JSONObject().put("hkIdentifier", Mapper.identifier(Kind.STEPS))
        return Batch(JSONObject().put(Target.MEASUREMENTS.key, JSONArray().put(entry)).toString(), key, 1, Target.MEASUREMENTS)
    }
}
