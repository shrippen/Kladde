package de.arianw.kladde.sync

import org.json.JSONArray
import org.json.JSONObject

/**
 * HealthLog as its phone API answers (1.50): what it keeps of the batches, with the two rules
 * corrections meet. A measurement has two identities, its id and its place (kind, end, stage),
 * deleted ones included; and one a person deleted in HealthLog stays deleted under its id.
 */
class FakeHealthLog : Transport {

    private enum class Deleted { NO, BY_PHONE, BY_PERSON }

    private class Row(var entry: JSONObject, var deleted: Deleted = Deleted.NO, var moved: Boolean = false) {
        val id: String get() = entry.getString("externalId")
        val kind: String get() = entry.getString("hkIdentifier")
        val place: List<Any?> get() = listOf(kind, entry.getString("endDate"), entry.opt("sleepStage"), moved)
    }

    private val rows = mutableListOf<Row>()
    private val trainings = mutableMapOf<String, JSONObject>()

    /** Ids refused because a person deleted them. */
    val refused = mutableListOf<String>()

    var online = true
    var version = "1.50.2"

    /** What a person hung on a training here (a FIT file's route), by its id; gone with it. */
    val routes = mutableSetOf<String>()

    /** The values held, e.g. "71.9 at 2001-03-04T07:00:00.000Z". */
    val values: List<String> get() = live().map { "${it.entry.getDouble("value")} at ${it.entry.getString("endDate")}" }.sorted()

    /** The stages held, e.g. "3 2001-03-04T01:00:00.000Z". */
    val stages: List<String> get() = live().map { "${it.entry.getInt("sleepStage")} ${it.entry.getString("startDate")}" }.sorted()

    val ids: List<String> get() = live().map { it.id }.sorted()

    val sessions: Map<String, String> get() = trainings.mapValues { it.value.getString("endedAt") }

    private fun live() = rows.filter { it.deleted == Deleted.NO }

    fun personDeletesAll() = rows.forEach { it.deleted = Deleted.BY_PERSON }

    fun personDeletes(id: String) = live().filter { it.id == id }.forEach { it.deleted = Deleted.BY_PERSON }

    override fun version(): Response =
        if (online) Response(200, """{"data":{"version":"$version"}}""") else Response(0, "offline")

    override fun postBatch(target: Target, body: String, key: String): Response {
        if (!online) {
            return Response(0, "offline")
        }
        val list = JSONObject(body).getJSONArray(target.key)
        when (target) {
            Target.MEASUREMENTS -> each(list) { store(it as JSONObject) }
            Target.WORKOUTS -> each(list) { trainings.putIfAbsent((it as JSONObject).getString("externalId"), it) }
            Target.MEASUREMENTS_GONE -> each(list) { id -> live().filter { it.id == id }.forEach { it.deleted = Deleted.BY_PHONE } }
            Target.WORKOUTS_GONE -> each(list) {
                trainings.remove(it)
                routes.remove(it)
            }
        }
        return Response(200, "{}")
    }

    private fun each(list: JSONArray, take: (Any) -> Unit) = (0 until list.length()).forEach { take(list.get(it)) }

    private fun store(entry: JSONObject) {
        val new = Row(entry)
        val sameId = rows.firstOrNull { it.kind == new.kind && it.id == new.id }
        val samePlace = rows.firstOrNull { it.place == new.place }
        if (sameId == null && samePlace == null) {
            rows += new
            return
        }

        val overwrites = new.id.startsWith("stats:")
        if (sameId?.deleted == Deleted.BY_PERSON && !overwrites) {
            refused += new.id
            return
        }
        if (sameId != null && sameId === samePlace && sameId.deleted == Deleted.NO && !overwrites) {
            return // a duplicate: the first write stays
        }
        if (sameId != null && samePlace != null && sameId !== samePlace) {
            samePlace.moved = true // out of the way, and no re-post brings it back
            samePlace.deleted = Deleted.BY_PERSON
        }
        val row = sameId ?: samePlace!!
        row.entry = entry
        row.deleted = Deleted.NO
    }
}

/** [n] entries as they are queued. */
fun entries(n: Int) = (0 until n).map { JSONObject().put("externalId", "e$it").put("value", it) }

/** HealthLog's answer when it took [inserted] entries. */
fun ok(inserted: Int) =
    Response(200, """{"data":{"processed":$inserted,"inserted":$inserted,"updated":0,"duplicates":0,"failed":0,"skipped":[],"entries":[]},"error":null}""")
