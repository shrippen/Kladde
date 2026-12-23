package de.arianw.kladde.sync

import android.app.Notification
import android.app.NotificationManager
import android.content.Context
import androidx.test.core.app.ApplicationProvider
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test
import org.junit.runner.RunWith
import org.robolectric.RobolectricTestRunner
import org.robolectric.Shadows.shadowOf
import org.robolectric.annotation.Config
import java.time.Duration
import java.time.Instant

@RunWith(RobolectricTestRunner::class)
@Config(sdk = [34])
class StallNoticeTest {

    private val context = ApplicationProvider.getApplicationContext<Context>()
    private val shown = shadowOf(context.getSystemService(NotificationManager::class.java))
    private val notice = StallNotice(context)
    private val start = Instant.parse("2026-12-01T08:00:00Z")
    private val later = start + StallNotice.PATIENCE + Duration.ofMinutes(1)

    private fun title(): String? =
        shown.getNotification(StallNotice.NOTICE_ID)?.extras?.getString(Notification.EXTRA_TITLE)

    @Test
    fun threeDaysWithoutASuccessAreAStall() {
        assertNull(StallNotice.stallOf(SessionState.OPEN, start, start + StallNotice.PATIENCE))
        assertEquals(Stall.NO_SUCCESS, StallNotice.stallOf(SessionState.OPEN, start, later))
    }

    @Test
    fun anEndedSessionIsToldAtOnce() {
        notice.check(SessionState.ENDED, start, start)
        assertEquals("Sign in again", title())
    }

    @Test
    fun oneStallIsToldOnce() {
        notice.check(SessionState.OPEN, start, later)
        assertEquals("Sync stands still", title())

        // Swiped away: the next runs stay quiet.
        context.getSystemService(NotificationManager::class.java).cancel(StallNotice.NOTICE_ID)
        notice.check(SessionState.OPEN, start, later + Duration.ofHours(1))
        assertNull(title())
    }

    @Test
    fun aSuccessTakesTheNoticeBackAndTheNextStallIsToldAgain() {
        notice.check(SessionState.OPEN, start, later)
        notice.check(SessionState.OPEN, later, later)
        assertNull(title())

        notice.check(SessionState.OPEN, later, later + Duration.ofDays(4))
        assertEquals("Sync stands still", title())
    }

    @Test
    fun withoutAnySuccessTheFirstRunCounts() {
        notice.check(SessionState.OPEN, null, start)
        assertNull(title())
        notice.check(SessionState.OPEN, null, later)
        assertEquals("Sync stands still", title())
    }

    @Test
    fun aNewSignInStartsOver() {
        notice.check(SessionState.OPEN, null, start)
        notice.check(SessionState.ENDED, null, start)
        notice.reset()
        assertNull(title())
        notice.check(SessionState.OPEN, null, later)
        assertNull(title())
    }

    @Test
    fun notAllowedYetIsToldOnceAllowed() {
        shown.setNotificationsEnabled(false)
        notice.check(SessionState.ENDED, start, start)
        assertNull(title())

        shown.setNotificationsEnabled(true)
        notice.check(SessionState.ENDED, start, start)
        assertEquals("Sign in again", title())
    }
}
