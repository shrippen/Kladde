package de.arianw.kladde.sync

import android.content.ContentValues
import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteException
import android.database.sqlite.SQLiteOpenHelper
import android.util.Log
import org.json.JSONObject
import java.security.SecureRandom
import java.time.Instant
import java.time.LocalDate
import java.util.Base64
import javax.crypto.AEADBadTagException
import javax.crypto.Mac
import javax.crypto.spec.SecretKeySpec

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
        db.execSQL("CREATE TABLE pending (key TEXT PRIMARY KEY, body TEXT NOT NULL, size INTEGER NOT NULL, created INTEGER NOT NULL, attempts INTEGER NOT NULL DEFAULT 0, due INTEGER NOT NULL, $TARGET_COLUMN, $KINDS_COLUMN)")
        db.execSQL("CREATE TABLE kv (name TEXT PRIMARY KEY, value TEXT)")
        db.execSQL("CREATE TABLE record_day (id TEXT NOT NULL, day TEXT NOT NULL, PRIMARY KEY (id, day))")
        db.execSQL("CREATE TABLE seen (kind TEXT PRIMARY KEY, at INTEGER NOT NULL)")
        db.execSQL(CREATE_SENT)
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
            db.execSQL("DROP TABLE IF EXISTS sent")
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
        // 0.2 -> 0.3: what was sent is noted from now on; the window once more fills it.
        if (oldVersion < SENT_VERSION) {
            db.execSQL(CREATE_SENT)
            readAgain(db)
        }
        // 0.2 -> 0.3: batches count their kinds; the queued ones go without.
        if (oldVersion < KINDS_VERSION) {
            db.execSQL("ALTER TABLE pending ADD COLUMN $KINDS_COLUMN")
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

    override fun enqueue(batches: List<Batch>, cursor: String?, recordDays: Map<String, Set<LocalDate>>, seen: Map<Kind, Instant>,
        sent: Map<String, List<Sent>>) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            insert(db, batches)
            putDays(db, recordDays)
            putSent(db, sent)
            putSeen(db, seen)
            if (cursor != null) {
                putValue(db, KEY_CURSOR, cursor)
            }
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    override fun enqueue(stream: Stream, batches: List<Batch>, cursor: String, readAt: Instant, seen: Map<Kind, Instant>,
        recordDays: Map<String, Set<LocalDate>>, sent: Map<String, List<Sent>>) {
        val db = writableDatabase
        db.beginTransaction()
        try {
            insert(db, batches)
            putDays(db, recordDays)
            putSent(db, sent)
            putSeen(db, seen)
            putValue(db, cursorKey(stream), cursor)
            putValue(db, readKey(stream), readAt.toString())
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    private fun putDays(db: SQLiteDatabase, recordDays: Map<String, Set<LocalDate>>) {
        for ((id, days) in recordDays) {
            db.delete("record_day", "id = ?", arrayOf(id))
            for (day in days) {
                db.insertWithOnConflict("record_day", null, ContentValues().apply {
                    put("id", id)
                    put("day", day.toString())
                }, SQLiteDatabase.CONFLICT_IGNORE)
            }
        }
    }

    private fun putSent(db: SQLiteDatabase, sent: Map<String, List<Sent>>) {
        for ((record, list) in sent) {
            db.delete("sent", "record = ?", arrayOf(record))
            for (s in list) {
                db.insertOrThrow("sent", null, ContentValues().apply {
                    put("record", record)
                    put("base", s.base)
                    put("id", s.id)
                    put("content", s.content)
                    put("place", s.place)
                })
            }
        }
    }

    override fun sentOf(record: String): List<Sent> {
        secret // if it was lost, the contents noted with it are emptied first
        return readableDatabase.rawQuery("SELECT base, id, content, place FROM sent WHERE record = ?", arrayOf(record)).use { c ->
            generateSequence {
                if (c.moveToNext()) Sent(record, c.getString(0), c.getString(1), c.getString(2), c.getString(3)) else null
            }.toList()
        }
    }

    override fun fingerprint(text: String): String {
        val mac = Mac.getInstance(HMAC).apply { init(SecretKeySpec(secret, HMAC)) }
        return mac.doFinal(text.toByteArray()).take(FINGERPRINT_BYTES).joinToString("") { "%02x".format(it) }
    }

    private val secret: ByteArray by lazy {
        val kept = try {
            value(KEY_SECRET)?.let(seal::open)
        } catch (_: AEADBadTagException) {
            null
        }
        kept?.let(Base64.getDecoder()::decode) ?: newSecret()
    }

    private fun newSecret(): ByteArray {
        val bytes = ByteArray(SECRET_BYTES).also(SecureRandom()::nextBytes)
        val db = writableDatabase
        db.beginTransaction()
        try {
            db.execSQL("UPDATE sent SET content = ''")
            putValue(db, KEY_SECRET, seal.close(Base64.getEncoder().encodeToString(bytes)))
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
        return bytes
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
                put("body", stored(b))
                put("size", b.size)
                put("created", now)
                put("due", 0L)
                put("target", b.target.name)
                put("kinds", kindsOf(b))
            }, SQLiteDatabase.CONFLICT_IGNORE)
        }
    }

    /** Ids to delete stay readable: they are no readings, and no second read brings them back. */
    private fun stored(batch: Batch): String = if (batch.target.deletes) batch.body else seal.close(batch.body)

    override fun next(now: Instant): Pending? =
        readableDatabase.rawQuery(
            // rowid, not created: the wall clock can go back, a new row's rowid cannot.
            "SELECT body, key, size, attempts, due, target FROM pending ORDER BY rowid LIMIT 1",
            null,
        ).use { c ->
            if (!c.moveToFirst() || !QueueStore.isDue(Instant.ofEpochMilli(c.getLong(4)), now)) {
                return null
            }
            val target = Target.entries.firstOrNull { it.name == c.getString(5) } ?: Target.MEASUREMENTS
            val body = try {
                if (target.deletes) c.getString(0) else seal.open(c.getString(0))
            } catch (_: AEADBadTagException) {
                startOver()
                throw QueueLostException()
            }
            Pending(Batch(body, c.getString(1), c.getInt(2), target), c.getInt(3))
        }

    /**
     * The Keystore lost the key: no reading in the queue can be read again. Drop them and mark
     * the cursors in one step, so the next run reads the same data from Health Connect once more.
     */
    private fun startOver() {
        val db = writableDatabase
        db.beginTransaction()
        try {
            val kept = Target.entries.filter { it.deletes }.map { it.name }
            db.delete("pending", "target NOT IN (${kept.joinToString { "?" }})", kept.toTypedArray())
            readAgain(db)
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
        writableDatabase.execSQL("UPDATE pending SET key = ?, body = ?, size = ?, kinds = ?, attempts = $attempts, due = 0 WHERE key = ?",
            arrayOf(with.key, stored(with), with.size, kindsOf(with), key))
    }

    override fun cursor(): String? = value(KEY_CURSOR)

    override fun cursor(stream: Stream): String? = value(cursorKey(stream))

    override fun readAt(stream: Stream): Instant? = value(readKey(stream))?.let(Instant::parse)

    override fun resetCursor() {
        putValue(writableDatabase, KEY_AGAIN, "1")
    }

    override fun startAgain() {
        if (value(KEY_AGAIN) == null) {
            return
        }
        val db = writableDatabase
        db.beginTransaction()
        try {
            readAgain(db)
            putValue(db, KEY_AGAIN, null)
            db.setTransactionSuccessful()
        } finally {
            db.endTransaction()
        }
    }

    private fun readAgain(db: SQLiteDatabase) {
        for (key in listOf(KEY_CURSOR) + Stream.entries.map(::cursorKey)) {
            val cursor = value(db, key) ?: continue
            putValue(db, key, Cursor.again(cursor))
        }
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

    override fun waiting(): Map<Topic, Int> =
        readableDatabase.rawQuery("SELECT kinds FROM pending", null).use { c ->
            val out = mutableMapOf<Topic, Int>()
            while (c.moveToNext()) {
                val counts = JSONObject(c.getString(0))
                Topic.entries.filter { counts.has(it.name) }.forEach { out.merge(it, counts.getInt(it.name), Int::plus) }
            }
            out
        }

    // {"STEPS": 12, "HEART_RATE": 144}
    private fun kindsOf(batch: Batch) = JSONObject(Topic.countOf(batch).mapKeys { it.key.name }).toString()

    private fun targetOf(name: String) = Target.entries.firstOrNull { it.name == name } ?: Target.MEASUREMENTS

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
        putValue(db, "status.errors", JSONObject(status.errors.mapKeys { it.key.name }).toString())
        putValue(db, "status.refused", JSONObject(status.refused.mapKeys { it.key.name }).toString())
    }

    override fun status(): SyncStatus = SyncStatus(
        lastRun = value("status.lastRun")?.let(Instant::parse),
        lastSuccess = value("status.lastSuccess")?.let(Instant::parse),
        lastError = value("status.lastError"),
        uploaded = value("status.uploaded")?.toIntOrNull() ?: 0,
        errors = errorsOf(value("status.errors")),
        refused = errorsOf(value("status.refused")),
    )

    private fun errorsOf(json: String?): Map<Topic, String> {
        val all = JSONObject(json ?: return emptyMap())
        return Topic.entries.filter { all.has(it.name) }.associateWith { all.getString(it.name) }
    }

    private fun value(name: String): String? = value(readableDatabase, name)

    private fun value(db: SQLiteDatabase, name: String): String? =
        db.rawQuery("SELECT value FROM kv WHERE name = ?", arrayOf(name)).use {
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
        private const val SENT_VERSION = 5 // the table sent
        private const val KINDS_VERSION = 6 // pending.kinds
        private const val VERSION = KINDS_VERSION
        private const val CREATE_SENT = "CREATE TABLE sent (record TEXT NOT NULL, base TEXT NOT NULL, id TEXT NOT NULL, content TEXT NOT NULL, place TEXT NOT NULL, PRIMARY KEY (record, id))"
        private const val KEY_SECRET = "fingerprint-secret"
        private const val HMAC = "HmacSHA256"
        private const val SECRET_BYTES = 32
        private const val FINGERPRINT_BYTES = 4
        private const val KEY_ALIAS = "kladde-queue"
        private const val KEY_WIPE = "wipe"
        private const val KEY_CURSOR = "hc.changesToken"
        private const val KEY_AGAIN = "hc.readAgain"
        private const val KINDS_COLUMN = "kinds TEXT NOT NULL DEFAULT '{}'"
        private const val TARGET_COLUMN = "target TEXT NOT NULL DEFAULT 'MEASUREMENTS'"
    }
}
