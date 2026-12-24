package de.arianw.kladde.sync

import org.json.JSONException
import org.json.JSONObject
import java.io.IOException
import java.time.Duration
import java.time.Instant
import kotlin.math.abs

/** HealthLog did not tell what it holds; [code] is one of [SyncError]. */
class NotToldException(val code: String) : Exception(code)

/**
 * What HealthLog holds of the entries sent before, as it says itself. The phone's own note
 * (QueueStore.sentOf) is empty after a new sign-in and for what was sent before 0.3.
 */
interface Held {

    /**
     * What it holds of [record], whose [entries] are its present state, changed last at
     * [modified]. An empty content: nothing to correct, it is the same or was changed later in
     * HealthLog. [CHANGED]: the phone's state is the later one.
     */
    fun sentOf(record: String, entries: List<JSONObject>, modified: Instant?): List<Sent>

    /** The ids it holds of [record]. */
    fun idsOf(record: String): List<String>

    /** Whether it holds [entry] under [id] and needs it no second time. */
    fun holds(entry: JSONObject, id: String): Boolean

    companion object {
        const val CHANGED = "changed"
        const val PREFIX = "hc:"

        val NOTHING = object : Held {
            override fun sentOf(record: String, entries: List<JSONObject>, modified: Instant?) = emptyList<Sent>()
            override fun idsOf(record: String) = emptyList<String>()
            override fun holds(entry: JSONObject, id: String) = false
        }

        /** hc:<record>, hc:<record>:<start>, hc:<record>:<start>:<content> … */
        fun recordOf(id: String): String = id.removePrefix(PREFIX).substringBefore(":")
    }
}

/** Single readings and the stages of nights; the later change counts (owner, 24.12.2026). */
class HeldReadings(rows: List<Row>) : Held {

    /** A line of GET /api/measurements. */
    class Row(val id: String, val type: String, val value: Double, val at: Instant, val stage: String, val changed: Instant)

    private val byRecord = rows.groupBy { Held.recordOf(it.id) }

    override fun sentOf(record: String, entries: List<JSONObject>, modified: Instant?): List<Sent> =
        byRecord[record].orEmpty().groupBy { it.id }.mapNotNull { (id, rows) -> sentOf(record, id, rows, entries, modified ?: Instant.MIN) }

    /** Systolic and diastolic are two [rows] under one id: corrected together, so decided together. */
    private fun sentOf(record: String, id: String, rows: List<Row>, entries: List<JSONObject>, modified: Instant): Sent? {
        val stale = rows.all { it.changed.isBefore(modified) } && rows.any { row -> entries.none { fits(it, row) && same(it, row) } }
        val entry = entries.firstOrNull { rows.any { row -> fits(it, row) } }
        if (entry == null) {
            // A stage the night has no more. One changed later in HealthLog stays there.
            return if (stale) Sent(record, id, id, Held.CHANGED) else null
        }
        return Sent(record, entry.getString("externalId"), id, if (stale) Held.CHANGED else "", Revisions.placeOf(entry))
    }

    override fun idsOf(record: String): List<String> = byRecord[record].orEmpty().map { it.id }.distinct()

    override fun holds(entry: JSONObject, id: String): Boolean =
        byRecord[Held.recordOf(id)].orEmpty().any { it.id == id && ofKind(entry, it) }

    /** Whether [row] came from [entry]: under its plain id, or as a correction under one more part. */
    private fun fits(entry: JSONObject, row: Row): Boolean {
        val base = entry.getString("externalId")
        return (row.id == base || row.id.startsWith("$base:")) && ofKind(entry, row)
    }

    private fun ofKind(entry: JSONObject, row: Row): Boolean {
        val pressure = PRESSURE[entry.getString("hkIdentifier")] ?: return true
        return row.type == pressure
    }

    private fun same(entry: JSONObject, row: Row): Boolean {
        val value = entry.getDouble("value") * if (entry.getString("unit") in FRACTIONS) PERCENT else 1.0
        val stage = if (entry.has("sleepStage")) STAGES[entry.getInt("sleepStage")] else ""
        return abs(value - row.value) < TOLERANCE && Instant.parse(entry.getString("endDate")) == row.at && stage == row.stage
    }

    companion object {
        /** HealthLog turns what goes out as a fraction into percent. */
        private val FRACTIONS = setOf("%", "fraction")
        private const val PERCENT = 100.0
        private const val TOLERANCE = 0.001

        /** The one record with two values; HealthLog's names for them. */
        private val PRESSURE = mapOf(
            Mapper.identifier(Kind.BLOOD_PRESSURE_SYSTOLIC) to "BLOOD_PRESSURE_SYS",
            Mapper.identifier(Kind.BLOOD_PRESSURE_DIASTOLIC) to "BLOOD_PRESSURE_DIA",
        )

        /** HealthLog's names of HKCategoryValueSleepAnalysis, by its number. */
        private val STAGES = listOf("IN_BED", "ASLEEP", "AWAKE", "CORE", "DEEP", "REM")

        fun rowOf(json: JSONObject) = Row(
            json.getString("externalId"),
            json.getString("type"),
            json.getDouble("value"),
            Instant.parse(json.getString("measuredAt")),
            if (json.isNull("sleepStage")) "" else json.getString("sleepStage"),
            // Without a time nothing there is overwritten.
            if (json.isNull("updatedAt")) Instant.MAX else Instant.parse(json.getString("updatedAt")),
        )
    }
}

/**
 * Trainings. HealthLog lets nobody change one, so where time or sport differ the phone's is
 * the later state. What else a training holds, its list does not tell.
 */
class HeldTrainings(rows: List<Row>) : Held {

    /** A line of GET /api/workouts. */
    class Row(val id: String, val sport: String, val start: Instant, val end: Instant)

    private val byRecord = rows.associateBy { Held.recordOf(it.id) }

    override fun sentOf(record: String, entries: List<JSONObject>, modified: Instant?): List<Sent> {
        val row = byRecord[record] ?: return emptyList()
        return listOf(Sent(record, row.id, row.id, if (entries.any { same(it, row) }) "" else Held.CHANGED))
    }

    override fun idsOf(record: String): List<String> = listOfNotNull(byRecord[record]?.id)

    /** Sent again all the same: HealthLog adds the course of the pulse where it has none. */
    override fun holds(entry: JSONObject, id: String) = false

    private fun same(entry: JSONObject, row: Row): Boolean =
        entry.getString("sportType") == row.sport && Instant.parse(entry.getString("startedAt")) == row.start &&
            Instant.parse(entry.getString("endedAt")) == row.end

    companion object {
        fun rowOf(json: JSONObject) = Row(
            json.getString("externalId"),
            json.getString("sportType"),
            Instant.parse(json.getString("startedAt")),
            Instant.parse(json.getString("endedAt")),
        )
    }
}

/** Asks HealthLog for what it holds, page by page; readings and nights share one answer. */
class HeldReader(private val transport: Transport) {

    private val measurements = mutableMapOf<Instant, Held>()

    /** What was measured from [window] on; null: nothing to compare. */
    fun readings(window: Instant?): Held {
        val from = window?.minus(MARGIN) ?: return Held.NOTHING
        return measurements.getOrPut(from) {
            HeldReadings(pages("$MEASUREMENTS?sourceEq=APPLE_HEALTH&sortDir=asc&from=$from", "measurements", MEASUREMENTS_PAGE, HeldReadings::rowOf))
        }
    }

    fun trainings(window: Instant?): Held {
        val from = window?.minus(MARGIN) ?: return Held.NOTHING
        return HeldTrainings(pages("$WORKOUTS?since=$from", "workouts", WORKOUTS_PAGE, HeldTrainings::rowOf))
    }

    /** Only what a source of the phone sent: no day totals, no other app's. */
    private fun <T> pages(path: String, key: String, size: Int, rowOf: (JSONObject) -> T): List<T> {
        val out = mutableListOf<T>()
        var offset = 0
        while (true) {
            val response = ask("$path&limit=$size&offset=$offset")
            // The page of the trainings can be switched off; they are taken in all the same.
            if (response.status == Uploader.HTTP_FORBIDDEN && path.startsWith(WORKOUTS)) {
                return emptyList()
            }
            if (response.status != Uploader.HTTP_OK) {
                throw NotToldException(SyncError.answer(response))
            }
            val (rows, total) = page(response.body, key)
            out += rows.filter { !it.isNull("externalId") && it.getString("externalId").startsWith(Held.PREFIX) }.map(rowOf)
            offset += rows.size
            if (rows.isEmpty() || offset >= total) {
                return out
            }
        }
    }

    private fun ask(path: String): Response = try {
        transport.get(path)
    } catch (e: IOException) {
        noAnswer(e)
    }

    /** A 200 that is not HealthLog's (a hotel's sign-in page) is no answer. */
    private fun page(body: String, key: String): Pair<List<JSONObject>, Int> = try {
        val data = JSONObject(body).getJSONObject("data")
        val rows = data.getJSONArray(key)
        (0 until rows.length()).map(rows::getJSONObject) to data.getJSONObject("meta").getInt("total")
    } catch (_: JSONException) {
        throw NotToldException(SyncError.OFFLINE)
    }

    private companion object {
        const val MEASUREMENTS = "/api/measurements"
        const val WORKOUTS = "/api/workouts"
        const val MEASUREMENTS_PAGE = 1000
        const val WORKOUTS_PAGE = 200 // HealthLog's limit

        /** A night begins before the window's first day; a time may have been corrected. */
        val MARGIN: Duration = Duration.ofDays(2)
    }
}
