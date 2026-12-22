package de.arianw.kladde.sync

import androidx.health.connect.client.records.Record
import java.time.Duration
import java.time.Instant
import java.util.TreeMap

/** One single reading of Health Connect (a weighing, a blood pressure) with its [samples]. */
class Reading(val id: String, val app: String, val modified: Instant, val samples: List<Sample>) {
    val time: Instant get() = samples.first().start
    val kind: Kind get() = samples.first().kind

    companion object {
        /** Null for a record without a value. */
        fun of(record: Record): Reading? {
            val samples = RecordSamples.samplesOf(record)
            if (samples.isEmpty()) {
                return null
            }
            return Reading(record.metadata.id, record.metadata.dataOrigin.packageName, record.metadata.lastModifiedTime, samples)
        }
    }
}

/**
 * Which single readings go to HealthLog (LF-15): one measurement that two apps wrote counts
 * once, as the app first in the order has it.
 *
 *   scale  07:00:00  72.4 kg  ─▶ sent
 *   copy   07:00:20  72.4 kg  ─▶ displaced (same kind, at most [SAME] apart)
 *   copy   07:05:00  72.1 kg  ─▶ sent
 *
 * Two of one app are two measurements, unless at the very same time: HealthLog has room for
 * one there, the one written last.
 */
object Readings {

    /** Two apps' readings at most this far apart are one measurement. */
    val SAME: Duration = Duration.ofMinutes(1)

    /**
     * How far one reading's coming or going is felt: it displaces a second app's, which makes
     * room for a third app's, a minute further each. Enough for six apps in a row.
     */
    val REACH: Duration = SAME.multipliedBy(5)

    /** [rivals]: the kept readings a displaced one is the same measurement as. */
    class Choice(val kept: List<Reading>, val displaced: List<Reading>, private val rivals: (Reading) -> List<Reading>) {

        /**
         * What [asked] names, and always both sides of a measurement: none is taken back
         * without all that take its place being sent, none sent beside the one it replaces.
         * One step only, so not certain in a row longer than [REACH]: in dense readings (SpO₂)
         * it would lead to the end of what was read.
         */
        fun only(asked: (Reading) -> Boolean): Choice {
            val named = (kept.filter(asked) + displaced.filter(asked).flatMap(rivals)).toSet()
            val sent = named + displaced.map(rivals).filter { r -> r.any { it in named } }.flatten()
            return Choice(sent.toList(), displaced.filter { d -> rivals(d).any { it in sent } }, rivals)
        }
    }

    fun select(readings: Collection<Reading>, ranking: Ranking): Choice {
        val byRank = ranking.by<Reading>({ it.app }, { it.time }).thenByDescending { it.modified }.thenBy { it.id }
        val taken = mutableMapOf<Kind, TreeMap<Instant, Reading>>()
        val rivals = { r: Reading ->
            taken[r.kind]?.subMap(r.time - SAME, true, r.time + SAME, true)?.values.orEmpty()
                .filter { it.app != r.app || it.time == r.time }
        }
        val (kept, displaced) = readings.sortedWith(byRank).partition { r ->
            val free = rivals(r).isEmpty()
            if (free) {
                taken.getOrPut(r.kind) { TreeMap() }[r.time] = r
            }
            free
        }
        return Choice(kept, displaced, rivals)
    }
}
