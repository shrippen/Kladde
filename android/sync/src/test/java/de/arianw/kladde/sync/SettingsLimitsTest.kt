package de.arianw.kladde.sync

import android.content.Context
import androidx.test.core.app.ApplicationProvider
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config

/** The limits of the two settings of the sync, which only the module holds. */
@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class SettingsLimitsTest {

    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val prefs = context.getSharedPreferences("kladde-sync", Context.MODE_PRIVATE)

    @Test
    fun theDaysAreLimitedWhenSet() {
        KladdeSync.setBackfillDays(context, 5000)
        assertEquals(365L, prefs.getLong("backfillDays", 0))

        KladdeSync.setBackfillDays(context, 0)
        assertEquals(1L, prefs.getLong("backfillDays", 0))
    }

    @Test
    fun storedValuesAreLimitedWhenRead() {
        prefs.edit().putLong("backfillDays", 3650).putLong("intervalMinutes", 100_000).apply()
        assertEquals(365L, KladdeSync.backfillDays(context))
        assertEquals(1440L, KladdeSync.intervalMinutes(context))

        prefs.edit().putLong("backfillDays", -1).putLong("intervalMinutes", 1).apply()
        assertEquals(1L, KladdeSync.backfillDays(context))
        assertEquals(15L, KladdeSync.intervalMinutes(context))
    }

    @Test
    fun nothingStoredGivesTheDefaults() {
        assertEquals(30L, KladdeSync.backfillDays(context))
        assertEquals(60L, KladdeSync.intervalMinutes(context))
    }

    @Test
    fun theAppIsToldTheLimits() {
        val limits = JSONObject(KladdeSync.limitsJson())
        val interval = limits.getJSONObject("interval")
        val backfill = limits.getJSONObject("backfill")

        assertEquals(listOf(15, 1440, 15), listOf("min", "max", "step").map { interval.getInt(it) })
        assertEquals(listOf(1, 365), listOf("min", "max").map { backfill.getInt(it) })
    }
}
