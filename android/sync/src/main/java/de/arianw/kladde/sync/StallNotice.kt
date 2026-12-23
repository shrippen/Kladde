package de.arianw.kladde.sync

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import de.arianw.kladde.R
import java.time.Duration
import java.time.Instant

/** Why the background sync stands still and only the user can help. */
enum class Stall { SIGNED_OUT, NO_SUCCESS }

/** Whether the vault still holds the session the user signed in with. */
enum class SessionState { OPEN, ENDED }

/**
 * Tells the user once per stall that no sync succeeds any more, e.g. the server ended the
 * session while the app was closed. A success or a new sign-in takes the notice back. It
 * names neither values nor the server: it may show on the lock screen.
 */
class StallNotice(private val context: Context) {

    private val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    private val manager = context.getSystemService(NotificationManager::class.java)

    /** After each run. */
    fun check(session: SessionState, lastSuccess: Instant?, now: Instant) {
        val stall = stallOf(session, lastSuccess ?: watchedSince(now), now)
        if (stall == null) {
            takeBack()
            return
        }
        // Not allowed (yet): not told either, so it comes once the user allows it.
        if (stall.name == prefs.getString(KEY_TOLD, null) || !manager.areNotificationsEnabled()) {
            return
        }

        show(stall)
        prefs.edit().putString(KEY_TOLD, stall.name).apply()
    }

    /** A new sign-in or a sign-out: nothing of the earlier session counts. */
    fun reset() {
        prefs.edit().remove(KEY_SINCE).apply()
        takeBack()
    }

    private fun takeBack() {
        prefs.edit().remove(KEY_TOLD).apply()
        manager.cancel(NOTICE_ID)
    }

    /** Never a success yet: the three days begin with the first run. */
    private fun watchedSince(now: Instant): Instant {
        prefs.getString(KEY_SINCE, null)?.let { return Instant.parse(it) }
        prefs.edit().putString(KEY_SINCE, now.toString()).apply()
        return now
    }

    private fun show(stall: Stall) {
        val (title, text) = when (stall) {
            Stall.SIGNED_OUT -> R.string.stall_signed_out to R.string.stall_signed_out_text
            Stall.NO_SUCCESS -> R.string.stall_no_success to R.string.stall_no_success_text
        }
        manager.createNotificationChannel(
            NotificationChannel(CHANNEL, context.getString(R.string.stall_channel), NotificationManager.IMPORTANCE_DEFAULT)
                .apply { description = context.getString(R.string.stall_channel_about) },
        )

        val open = context.packageManager.getLaunchIntentForPackage(context.packageName)
            ?.let { PendingIntent.getActivity(context, 0, it, PendingIntent.FLAG_IMMUTABLE) }
        manager.notify(NOTICE_ID, Notification.Builder(context, CHANNEL)
            .setSmallIcon(R.drawable.kladde_notice)
            .setContentTitle(context.getString(title))
            .setContentText(context.getString(text))
            .setStyle(Notification.BigTextStyle().bigText(context.getString(text)))
            .setContentIntent(open)
            .setAutoCancel(true)
            .build())
    }

    companion object {
        private const val PREFS = "kladde-stall"
        private const val KEY_SINCE = "since"
        private const val KEY_TOLD = "told"
        private const val CHANNEL = "stall"
        const val NOTICE_ID = 1

        /** A weekend away from the home network is no stall. */
        val PATIENCE: Duration = Duration.ofDays(3)

        fun stallOf(session: SessionState, since: Instant, now: Instant): Stall? = when {
            session == SessionState.ENDED -> Stall.SIGNED_OUT
            Duration.between(since, now) > PATIENCE -> Stall.NO_SUCCESS
            else -> null
        }
    }
}
