package de.arianw.kladde.sync

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import androidx.test.core.app.ApplicationProvider
import org.json.JSONArray
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.time.Instant

/** The same behaviour against the real SQLite queue (Robolectric's SQLite on the JVM). */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class UploaderSqliteTest : UploaderTest() {
    // Empty each time: a test may ask for several stores, MemoryStore starts empty too.
    override fun newStore(): SqliteQueueStore {
        val context = ApplicationProvider.getApplicationContext<Context>()
        context.deleteDatabase(SqliteQueueStore.NAME)
        return SqliteQueueStore(context)
    }

    /**
     * The app asks for the status every two seconds of a run, which deletes batches meanwhile:
     * megabytes of them must not be read for it.
     */
    @Test
    fun theStatusReadsNoBatch() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        newStore().use { store ->
            store.enqueue(listOf(steps("k1")), null, emptyMap(), emptyMap())
        }
        SQLiteDatabase.openDatabase(context.getDatabasePath(SqliteQueueStore.NAME).path, null, SQLiteDatabase.OPEN_READWRITE).use {
            it.execSQL("UPDATE pending SET body = 'gone'")
        }
        val line = SqliteQueueStore(context).use { KladdeSync.kindsJson(it).getJSONObject(0) }
        assertEquals("steps 1", "${line.getString("kind")} ${line.getInt("waiting")}")
    }

    /** From 0.2 on: what waits goes on waiting, only without its kind. */
    @Test
    fun theQueueOfTheLastReleaseIsKept() {
        val context = ApplicationProvider.getApplicationContext<Context>()
        newStore().use { it.enqueue(listOf(steps("k1")), "t1", emptyMap(), emptyMap()) }
        SQLiteDatabase.openDatabase(context.getDatabasePath(SqliteQueueStore.NAME).path, null, SQLiteDatabase.OPEN_READWRITE).use {
            it.execSQL("ALTER TABLE pending RENAME TO newer")
            it.execSQL("CREATE TABLE pending (key TEXT PRIMARY KEY, body TEXT NOT NULL, size INTEGER NOT NULL, created INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, due INTEGER NOT NULL, target TEXT NOT NULL DEFAULT 'MEASUREMENTS')")
            it.execSQL("INSERT INTO pending SELECT key, body, size, created, attempts, due, target FROM newer")
            it.execSQL("DROP TABLE newer")
            it.version = 3
        }
        SqliteQueueStore(context).use { store ->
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
