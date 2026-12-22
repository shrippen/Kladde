package de.arianw.kladde.sync

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteException
import android.database.sqlite.SQLiteOpenHelper
import android.util.Log
import java.time.Instant
import java.time.LocalDate
import javax.crypto.AEADBadTagException

/**
 * QueueStore in the app's private SQLite database (kladde-sync.db). The bodies of the waiting
 * batches, the readings in it, are encrypted with [seal] (NF-02).
 */
class SqliteQueueStore(context: Context, private val seal: Seal = Seal.keystore(KEY_ALIAS)) :
    SQLiteOpenHelper(context, NAME, null, VERSION), QueueStore {

    /** After the update that encrypts, the plain text is still in the file's free space. */
    override fun onOpen(db: SQLiteDatabase) {
        val due = db.rawQuery("SELECT 1 FROM kv WHERE name = ?", arrayOf(KEY_WIPE)).use { it.moveToFirst() }
        if (!due) {
            return
        }
        try {
            // Writes the file anew without it; not possible inside onUpgrade's transaction.
            db.execSQL("VACUUM")
            db.delete("kv", "name = ?", arrayOf(KEY_WIPE))
        } catch (e: SQLiteException) {
            // Disk full or a run at work: the queue is usable, the next opening tries again.
            Log.w("Kladde", "old queue text not wiped yet: ${e.javaClass.simpleName}")
        }
    }

    override fun onCreate(db: SQLiteDatabase) {
        db.execSQL("CREATE TABLE pending (key TEXT PRIMARY KEY, body TEXT NOT NULL, size INTEGER NOT NULL, created INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, due INTEGER NOT NULL, $TARGET_COLUMN)")
        db.execSQL("CREATE TABLE kv (name TEXT PRIMARY KEY, value TEXT)")
        db.execSQL("CREATE TABLE record_day (id TEXT NOT NULL, day TEXT NOT NULL, PRIMARY KEY (id, day))")
        db.execSQL("CREATE TABLE seen (kind TEXT PRIMARY KEY, at INTEGER NOT NULL)")
    }

    override fun onUpgrade(db: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        // Android reads oldVersion before the transaction: opened twice at once (page and
        // background run), the other one may be done by now. Encrypting twice loses the queue.
        if (db.version >= newVersion) {
            return
        }
        if (oldVersion < RELEASED_VERSION) {
            // Builds before 0.1.0: no migrations, start over.
            db.execSQL("DROP TABLE IF EXISTS pending")
            db.execSQL("DROP TABLE IF EXISTS kv")
            db.execSQL("DROP TABLE IF EXISTS record_day")
            db.execSQL("DROP TABLE IF EXISTS seen")
            onCreate(db)
            return
        }
        // 0.1.0 -> 0.2: batches name their endpoint; the queued ones are all measurements.
        if (oldVersion < TARGET_VERSION) {
            db.execSQL("ALTER TABLE pending ADD COLUMN $TARGET_COLUMN")
        }
        // 0.2 -> 0.3: what waits is kept, encrypted from now on.
        if (oldVersion < SEALED_VERSION) {
            sealAll(db)
            putValue(db, KEY_WIPE, "due")
        }
    }

    private fun sealAll(db: SQLiteDatabase) {
        val keys = db.rawQuery("SELECT key FROM pending", null).use { c ->
            generateSequence { if (c.moveToNext()) c.getString(0) else null }.toList()
        }
        // One by one: all bodies at once could be a year of readings.
        for (key in keys) {
            val body = db.rawQuery("SELECT body FROM pending WHERE key = ?", arrayOf(key)).use {
                it.moveToFirst()
                it.getString(0)
            }
            db.execSQL("UPDATE pending SET body = ? WHERE key = ?", arrayOf(seal.close(body), key))
        }
    }

    override fun enqueue(batches: List<Batch>, cursor: String?, recordDays: Map<String, Set<LocalDate>>, seen: Map<Kind, Instant>) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            insert(db, batches)
            for ((id, days) in recordDays) {
                db.delete("record_day", "id = ?", arrayOf(id))
                for (day in days) {
                    db.insertWithOnConflict("record_day", null, ContentValues().apply {
                        put("id", id)
                        put("day", day.toString())
                    }, SQLiteDatabase.CONFLICT_IGNORE)
                }
            }
            putSeen(db, seen)
            if (cursor != null) {
                putValue(db, KEY_CURSOR, cursor)
            }
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    override fun enqueue(stream: Stream, batches: List<Batch>, cursor: String, readAt: Instant, seen: Map<Kind, Instant>) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            insert(db, batches)
            putSeen(db, seen)
            putValue(db, cursorKey(stream), cursor)
            putValue(db, readKey(stream), readAt.toString())
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    private fun putSeen(db: SQLiteDatabase, seen: Map<Kind, Instant>) {
        for ((kind, at) in seen) {
            db.execSQL("INSERT INTO seen (kind, at) VALUES (?, ?) ON CONFLICT(kind) DO UPDATE SET at = MAX(at, excluded.at)",
                arrayOf(kind.name, at.toEpochMilli()))
        }
    }

    private fun insert(db: SQLiteDatabase, batches: List<Batch>) {
        val now = System.currentTimeMillis()
        for (b in batches) {
            db.insertWithOnConflict("pending", null, ContentValues().apply {
                put("key", b.key)
                put("body", seal.close(b.body))
                put("size", b.size)
                put("created", now)
                put("due", 0L)
                put("target", b.target.name)
            }, SQLiteDatabase.CONFLICT_IGNORE)
        }
    }

    override fun next(now: Instant): Pending? =
        readableDatabase.rawQuery(
            // rowid, not created: the wall clock can go back, a new row's rowid cannot.
            "SELECT body, key, size, attempts, due, target FROM pending ORDER BY rowid LIMIT 1",
            null,
        ).use { c ->
            if (!c.moveToFirst() || !QueueStore.isDue(Instant.ofEpochMilli(c.getLong(4)), now)) {
                return null
            }
            val body = try {
                seal.open(c.getString(0))
            } catch (_: AEADBadTagException) {
                startOver()
                throw QueueLostException()
            }
            val target = Target.entries.firstOrNull { it.name == c.getString(5) } ?: Target.MEASUREMENTS
            Pending(Batch(body, c.getString(1), c.getInt(2), target), c.getInt(3))
        }

    /**
     * The Keystore lost the key: nothing in the queue can be read again. Drop it and forget the
     * cursors in one step, so the next run reads the same data from Health Connect once more.
     */
    private fun startOver() {
        val db = writableDatabase
        db.beginTransaction()
        try {
            db.delete("pending", null, null)
            resetCursor()
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    override fun done(key: String) {
        writableDatabase.delete("pending", "key = ?", arrayOf(key))
    }

    override fun retryAt(key: String, at: Instant) {
        writableDatabase.execSQL("UPDATE pending SET attempts = attempts + 1, due = ? WHERE key = ?",
            arrayOf(at.toEpochMilli(), key))
    }

    override fun replace(key: String, with: Batch?, keepAttempts: Boolean) {
        if (with == null) {
            done(key)
            return
        }
        // In place: same rowid, so the batch keeps its turn in the queue.
        val attempts = if (keepAttempts) "attempts" else "0"
        writableDatabase.execSQL("UPDATE pending SET key = ?, body = ?, size = ?, attempts = $attempts, due = 0 WHERE key = ?",
            arrayOf(with.key, seal.close(with.body), with.size, key))
    }

    override fun cursor(): String? = value(KEY_CURSOR)

    override fun cursor(stream: Stream): String? = value(cursorKey(stream))

    override fun readAt(stream: Stream): Instant? = value(readKey(stream))?.let(Instant::parse)

    override fun resetCursor() {
        val keys = listOf(KEY_CURSOR) + Stream.entries.flatMap { listOf(cursorKey(it), readKey(it)) }
        writableDatabase.delete("kv", "name IN (${keys.joinToString { "?" }})", keys.toTypedArray())
    }

    // hc.workoutsToken, hc.workoutsReadAt …
    private fun cursorKey(stream: Stream) = "hc.${stream.key}Token"

    private fun readKey(stream: Stream) = "hc.${stream.key}ReadAt"

    override fun daysOf(recordId: String): Set<LocalDate> =
        readableDatabase.rawQuery("SELECT day FROM record_day WHERE id = ?", arrayOf(recordId)).use { c ->
            val out = mutableSetOf<LocalDate>()
            while (c.moveToNext()) {
                out += LocalDate.parse(c.getString(0))
            }
            out
        }

    override fun pendingCount(): Int =
        readableDatabase.rawQuery("SELECT COALESCE(SUM(size), 0) FROM pending", null).use {
            if (it.moveToFirst()) it.getInt(0) else 0
        }

    override fun lastSeen(): Map<Kind, Instant> =
        readableDatabase.rawQuery("SELECT kind, at FROM seen", null).use { c ->
            val out = mutableMapOf<Kind, Instant>()
            while (c.moveToNext()) {
                val kind = Kind.entries.firstOrNull { it.name == c.getString(0) } ?: continue
                out[kind] = Instant.ofEpochMilli(c.getLong(1))
            }
            out
        }

    override fun setStatus(status: SyncStatus) {
        val db = writableDatabase
        putValue(db, "status.lastRun", status.lastRun?.toString())
        putValue(db, "status.lastSuccess", status.lastSuccess?.toString())
        putValue(db, "status.lastError", status.lastError)
        putValue(db, "status.uploaded", status.uploaded.toString())
    }

    override fun status(): SyncStatus = SyncStatus(
        lastRun = value("status.lastRun")?.let(Instant::parse),
        lastSuccess = value("status.lastSuccess")?.let(Instant::parse),
        lastError = value("status.lastError"),
        uploaded = value("status.uploaded")?.toIntOrNull() ?: 0,
    )

    private fun value(name: String): String? =
        readableDatabase.rawQuery("SELECT value FROM kv WHERE name = ?", arrayOf(name)).use {
            if (it.moveToFirst() && !it.isNull(0)) it.getString(0) else null
        }

    private fun putValue(db: SQLiteDatabase, name: String, value: String?) {
        db.insertWithOnConflict("kv", null, ContentValues().apply {
            put("name", name)
            put("value", value)
        }, SQLiteDatabase.CONFLICT_REPLACE)
    }

    companion object {
        const val NAME = "kladde-sync.db"
        private const val RELEASED_VERSION = 2 // the schema of 0.1.0
        private const val TARGET_VERSION = 3 // pending.target
        private const val SEALED_VERSION = 4 // pending.body encrypted
        private const val VERSION = SEALED_VERSION
        private const val KEY_ALIAS = "kladde-queue"
        private const val KEY_WIPE = "wipe"
        private const val KEY_CURSOR = "hc.changesToken"
        private const val TARGET_COLUMN = "target TEXT NOT NULL DEFAULT 'MEASUREMENTS'"
    }
}
