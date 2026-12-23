package de.arianw.kladde.sync

import android.content.Context
import androidx.health.connect.client.records.StepsRecord
import androidx.test.core.app.ApplicationProvider
import kotlinx.coroutines.runBlocking
import org.json.JSONObject
import org.junit.Assert.assertEquals
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.annotation.Config
import java.time.Instant
import java.time.LocalDate
import java.time.ZoneId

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

    @Test
    fun theMigrationStartsBeforeTheLargestWindow() = runBlocking {
        // Read on the day of 0.1.0 with the most days there are: one day before the window.
        KladdeSync.setBackfillDays(context, Long.MAX_VALUE)
        val fake = FakeHealthConnect()
        DayTotalSource(fake.client, setOf(StepsRecord::class)).read(
            "StepsRecord|token", ZoneId.of("UTC"), KladdeSync.backfillDays(context), { emptySet() },
            Instant.parse("2026-11-01T12:00:00Z"))

        assertEquals(LocalDate.of(2025, 11, 1).atStartOfDay(), fake.periods.single().first)
    }
}
