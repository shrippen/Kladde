package de.arianw.kladde.sync

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import androidx.health.connect.client.records.ExerciseSessionRecord as Ex
import androidx.test.core.app.ApplicationProvider
import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNotEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertThrows
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.io.File
import java.security.KeyStoreException
import java.time.Instant
import javax.crypto.KeyGenerator

/** What only the database on disk has: encryption, updates from earlier versions. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class SqliteQueueStoreTest {

    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val now = Instant.parse("2001-03-04T12:00:00Z")
    private val offline = Transport { _, _, _ -> Response(0, "offline") }

    @Before
    fun startEmpty() {
        context.deleteDatabase(SqliteQueueStore.NAME)
    }

    @Test
    fun noReadingIsOnDiskInPlainText() {
        SqliteQueueStore(context, testSeal()).use {
            it.enqueue(listOf(Batch(SECRET, "a", 1)), "cursor", emptyMap(), emptyMap())
            it.replace("a", Batch(SECRET, "b", 1))
        }
        assertFalse(filesContain(SECRET))
    }

    /** Android reads no row above 2 MB; one it cannot read would hold up everything behind it. */
    @Test
    fun trainingsWithTheirPulseFitIntoARow() {
        val run = Session("a", "org.example.gym", Ex.EXERCISE_TYPE_RUNNING, null, now.minusSeconds(3600), now)
        val pulse = List(3600) { s -> run.start.plusMillis(s * 1000L + 123).let { Sample(Kind.HEART_RATE, "h", run.app, it, it, 142.0) } }
        val training = WorkoutMapper.entry(SessionGroup(listOf(run)), pulse)
        val trainings = List(100) { JSONObject(training.toString()).put("externalId", "hc:$it") }
        SqliteQueueStore(context, testSeal()).use { store ->
            store.enqueue(Batches.make(trainings, Trigger.MANUAL, Target.WORKOUTS), "cursor", emptyMap(), emptyMap())
            var read = 0
            while (true) {
                val batch = store.next(now)?.batch ?: break
                read += batch.size
                store.done(batch.key)
            }
            assertEquals(100, read)
        }
    }

    @Test
    fun anUpdateKeepsWhatWaitsAndEncryptsIt() {
        createVersion3 { db ->
            db.execSQL("INSERT INTO pending (key, body, size, created, attempts, due) VALUES ('a', '$SECRET', 2, 0, 3, 0)")
            db.execSQL("INSERT INTO pending (key, body, size, created, due, target) VALUES ('b', '{}', 1, 0, 0, 'WORKOUTS')")
            db.execSQL("INSERT INTO kv VALUES ('hc.changesToken', 'cursor')")
        }

        SqliteQueueStore(context, testSeal()).use {
            val first = it.next(now)!!
            assertEquals(SECRET, first.batch.body)
            assertEquals(3, first.attempts)
            assertEquals("again|cursor", it.cursor())

            it.done("a")
            assertEquals("{}", it.next(now)!!.batch.body)
            assertEquals(Target.WORKOUTS, it.next(now)!!.batch.target)
        }
    }

    @Test
    fun anUpdateLeavesNoPlainTextBehind() {
        createVersion3(::leaveUploaded)
        SqliteQueueStore(context, testSeal()).use { it.pendingCount() }
        assertFalse(filesContain(SECRET))
    }

    @Test
    fun aWipeCutOffIsMadeUpFor() {
        createVersion3(::leaveUploaded)
        // The update is stored, then the process ends before the file is written anew.
        val file = context.getDatabasePath(SqliteQueueStore.NAME).path
        SQLiteDatabase.openDatabase(file, null, SQLiteDatabase.OPEN_READWRITE).use { db ->
            db.beginTransaction()
            SqliteQueueStore(context, testSeal()).onUpgrade(db, 3, 6)
            db.version = 6
            db.setTransactionSuccessful()
            db.endTransaction()
        }
        assertTrue(filesContain(SECRET))

        SqliteQueueStore(context, testSeal()).use { it.pendingCount() }
        assertFalse(filesContain(SECRET))
    }

    /** Two openings at once both see version 3; the second update must not encrypt once more. */
    @Test
    fun aSecondUpdateChangesNothing() {
        createVersion3(::leaveUploaded)
        SqliteQueueStore(context, testSeal()).use {
            assertEquals(SECRET, it.next(now)!!.batch.body)
            it.onUpgrade(it.writableDatabase, 3, 4)
            assertEquals(SECRET, it.next(now)!!.batch.body)
        }
    }

    @Test
    fun aKeystoreErrorIsNamedWhileSomethingWaits() = runBlocking {
        val key = KeyGenerator.getInstance("AES").apply { init(256) }.generateKey()
        var locked = false
        SqliteQueueStore(context, Seal { if (locked) throw KeyStoreException("locked") else key }).use {
            it.enqueue(listOf(Batch(SECRET, "a", 1)), "cursor", emptyMap(), emptyMap())
            locked = true
            val status = SyncRunner(it, offline).run({ _, _, _ ->
                DayTotalSource.Read(emptyList(), null, emptyMap())
            }, Trigger.MANUAL, now)
            assertEquals("sync.keystore|KeyStoreException: locked", status.lastError)
            assertEquals(1, it.pendingCount())
        }
    }

    @Test
    fun aRefusalIsKeptWhenTheKeystoreFailsAfterIt() {
        val key = KeyGenerator.getInstance("AES").apply { init(256) }.generateKey()
        var locked = false
        SqliteQueueStore(context, Seal { if (locked) throw KeyStoreException("locked") else key }).use {
            val weight = JSONObject().put("hkIdentifier", Mapper.identifier(Kind.WEIGHT))
            it.enqueue(Batches.make(listOf(weight, weight), Trigger.MANUAL, max = 1), "cursor", emptyMap(), emptyMap())
            val result = Uploader(it) { _, _, _ -> locked = true; Response(422, "{}") }.flush(now)
            assertEquals("sync.keystore|KeyStoreException: locked", result.error)
            assertEquals(mapOf(Topic.WEIGHT to "sync.http|422|"), result.refused)
        }
    }

    @Test
    fun aLostKeyIsNoSuccess() = runBlocking {
        SqliteQueueStore(context, testSeal()).use {
            it.enqueue(listOf(Batch(SECRET, "a", 1)), "cursor", emptyMap(), emptyMap())
        }
        SqliteQueueStore(context, testSeal()).use {
            val status = SyncRunner(it, offline).run({ _, _, _ ->
                DayTotalSource.Read(emptyList(), null, emptyMap())
            }, Trigger.MANUAL, now)
            assertNull(status.lastSuccess)
            assertEquals(Uploader.QUEUE_LOST, status.lastError)
            assertEquals("sync.queue_lost", status.lastError)
        }
    }

    @Test
    fun aKeystoreErrorIsNamedAsSuch() = runBlocking {
        SqliteQueueStore(context, Seal { throw KeyStoreException("locked") }).use {
            val read = DayTotalSource.Read(listOf(Sample(Kind.STEPS, "kladde-test-1", "test.example.app", now.minusSeconds(60), now, 10.0)), "cursor", emptyMap())
            val status = SyncRunner(it, offline).run({ _, _, _ -> read }, Trigger.MANUAL, now)
            assertEquals("sync.keystore|KeyStoreException: locked", status.lastError)
            assertNull(it.cursor())
        }
    }

    @Test
    fun aLostKeyReadsEverythingAgain() {
        SqliteQueueStore(context, testSeal()).use {
            it.enqueue(listOf(Batch(SECRET, "a", 1)), "cursor", emptyMap(), emptyMap())
            it.enqueue(Stream.SLEEP, listOf(Batch(SECRET, "b", 1)), "sleep", now, emptyMap())
        }

        SqliteQueueStore(context, testSeal()).use {
            assertThrows(QueueLostException::class.java) { it.next(now) }
            assertEquals(0, it.pendingCount())
            assertEquals("again|cursor", it.cursor())
            assertEquals("again|sleep", it.cursor(Stream.SLEEP))
        }
    }

    @Test
    fun aLostKeyDoesNotMakeEverythingACorrection() {
        val entry = { JSONObject().put("externalId", "hc:kladde-test-1").put("value", 72.4) }
        val seal = testSeal()
        SqliteQueueStore(context, seal).use {
            val first = Revisions(it, Replace.NEW_ID).of(mapOf("kladde-test-1" to listOf(entry())), emptyMap())
            it.enqueue(emptyList(), "cursor", emptyMap(), emptyMap(), first.sent)
        }
        // The hash cannot be had without the key: another store hashes otherwise.
        val noted = SqliteQueueStore(context, seal).use { it.sentOf("kladde-test-1").single() to it.fingerprint("x") }
        SqliteQueueStore(context, testSeal()).use {
            val again = Revisions(it, Replace.NEW_ID).of(mapOf("kladde-test-1" to listOf(entry())), emptyMap())
            assertEquals(emptyList<String>(), again.deletes)
            assertEquals("hc:kladde-test-1", again.sent.getValue("kladde-test-1").single().id)
            assertNotEquals(noted.first.content, again.sent.getValue("kladde-test-1").single().content)
            assertNotEquals(noted.second, it.fingerprint("x"))
        }
    }

    @Test
    fun aLostKeyKeepsWhatIsToBeDeleted() {
        SqliteQueueStore(context, testSeal()).use {
            val batches = Batches.deletes(listOf("hc:kladde-test-1"), Target.MEASUREMENTS_GONE) + Batch(SECRET, "a", 1)
            it.enqueue(listOf(Batch(SECRET, "first", 1)) + batches, "cursor", emptyMap(), emptyMap())
        }
        SqliteQueueStore(context, testSeal()).use {
            assertThrows(QueueLostException::class.java) { it.next(now) }
            assertEquals(Target.MEASUREMENTS_GONE, it.next(now)!!.batch.target)
            assertEquals(1, it.pendingCount())
        }
    }

    /** One batch waits, a longer one was uploaded: SQLite leaves its text in the freed pages. */
    private fun leaveUploaded(db: SQLiteDatabase) {
        db.execSQL("INSERT INTO pending (key, body, size, created, due) VALUES ('a', '$SECRET', 2, 0, 0)")
        db.execSQL("INSERT INTO pending (key, body, size, created, due) VALUES ('b', '${SECRET.repeat(500)}', 2, 0, 0)")
        db.execSQL("DELETE FROM pending WHERE key = 'b'")
    }

    /** The database as 0.2 left it. */
    private fun createVersion3(fill: (SQLiteDatabase) -> Unit) {
        val file = context.getDatabasePath(SqliteQueueStore.NAME)
        file.parentFile!!.mkdirs()
        SQLiteDatabase.openDatabase(file.path, null, SQLiteDatabase.CREATE_IF_NECESSARY or SQLiteDatabase.NO_LOCALIZED_COLLATORS).use { db ->
            // Some SQLite builds overwrite or cut off what is deleted; the update must not rely on it.
            db.execSQL("PRAGMA auto_vacuum = NONE")
            db.rawQuery("PRAGMA secure_delete = OFF", null).use { it.moveToFirst() }
            db.execSQL("CREATE TABLE pending (key TEXT PRIMARY KEY, body TEXT NOT NULL, size INTEGER NOT NULL, created INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, due INTEGER NOT NULL, target TEXT NOT NULL DEFAULT 'MEASUREMENTS')")
            db.execSQL("CREATE TABLE kv (name TEXT PRIMARY KEY, value TEXT)")
            db.execSQL("CREATE TABLE record_day (id TEXT NOT NULL, day TEXT NOT NULL, PRIMARY KEY (id, day))")
            db.execSQL("CREATE TABLE seen (kind TEXT PRIMARY KEY, at INTEGER NOT NULL)")
            fill(db)
            db.version = 3
        }
        assertTrue(filesContain(SECRET))
    }

    /** Looks into the database and whatever SQLite keeps beside it (journal, WAL). */
    private fun filesContain(text: String): Boolean {
        val dir: File = context.getDatabasePath(SqliteQueueStore.NAME).parentFile!!
        return dir.listFiles()!!.any { text in String(it.readBytes(), Charsets.ISO_8859_1) }
    }

    private companion object {
        const val SECRET = """{"entries":[{"value":72.5,"externalId":"kladde-test-1"}]}"""
    }
}
