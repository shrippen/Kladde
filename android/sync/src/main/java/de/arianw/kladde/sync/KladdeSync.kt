package de.arianw.kladde.sync

import android.Manifest
import android.app.Activity
import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.provider.Settings
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.Record
import androidx.work.Constraints
import androidx.work.ExistingPeriodicWorkPolicy
import androidx.work.ExistingWorkPolicy
import androidx.work.NetworkType
import androidx.work.OneTimeWorkRequestBuilder
import androidx.work.PeriodicWorkRequestBuilder
import androidx.work.WorkInfo
import androidx.work.WorkManager
import androidx.work.workDataOf
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.runBlocking
import org.json.JSONArray
import org.json.JSONObject
import java.time.Duration
import java.time.Instant
import java.util.concurrent.TimeUnit
import kotlin.reflect.KClass

/**
 * What the Qt app calls through JNI (static methods, strings in and out). Everything else
 * in this module is internal to the sync.
 */
object KladdeSync {

    private const val PERIODIC = "kladde-sync"
    private const val ONCE = "kladde-sync-now"
    private const val PREFS = "kladde-sync"
    private const val KEY_INTERVAL = "intervalMinutes"
    private const val KEY_BACKFILL = "backfillDays"
    // The limits and defaults of both settings; the app asks for them (limitsJson).
    private const val DEFAULT_INTERVAL = 60L // LF-13, minutes
    private const val MIN_INTERVAL = 15L     // WorkManager's floor
    private const val MAX_INTERVAL = 24 * 60L
    private const val INTERVAL_STEP = 15L
    private const val DEFAULT_BACKFILL = 30L // days
    private const val MIN_BACKFILL = 1L
    private const val MAX_BACKFILL = 365L
    private const val KEY_ASKED = "askedToNotify"
    private const val NOTIFICATIONS = Manifest.permission.POST_NOTIFICATIONS
    private val READINGS_LOOK: Duration = Duration.ofDays(30)
    const val PERMISSION_REQUEST = 4711

    /** Without these the sync has nothing to do: the watch's kinds, history, background. */
    private val REQUIRED: Set<String> =
        (DayTotalSource.TYPES + SleepSource.TYPES).map { HealthPermission.getReadPermission(it) }.toSet() +
            HealthPermission.PERMISSION_READ_HEALTH_DATA_HISTORY +
            HealthPermission.PERMISSION_READ_HEALTH_DATA_IN_BACKGROUND

    /** Read once allowed; each source skips what is not (readings, trainings). */
    private val OPTIONAL: Set<String> =
        (DayTotalSource.OPTIONAL_TYPES + ReadingSource.TYPES + WorkoutSource.TYPES + WorkoutSource.OPTIONAL_STATS).map { HealthPermission.getReadPermission(it) }.toSet()

    val READ_PERMISSIONS: Set<String> = REQUIRED + OPTIONAL

    @JvmStatic
    fun available(context: Context): Boolean =
        HealthConnectClient.getSdkStatus(context) == HealthConnectClient.SDK_AVAILABLE

    /**
     * Where the session lives and the app's device id; the tokens come through begin().
     * `fresh`, a new sign-in: drop what an earlier session left (queue, cursor, status), it
     * may belong to another account or server. The vault already holds the new session.
     */
    @JvmStatic
    fun configure(context: Context, server: String, deviceId: String, fresh: Boolean) {
        if (fresh) {
            val work = WorkManager.getInstance(context)
            work.cancelUniqueWork(PERIODIC)
            work.cancelUniqueWork(ONCE)
            context.deleteDatabase(SqliteQueueStore.NAME)
            StallNotice(context).reset()
        }
        val credentials = Credentials(context)
        credentials.server = server.trim().trimEnd('/')
        credentials.deviceId = deviceId
    }

    @Volatile
    private var vault: TokenVault? = null

    /** The one vault of the process: the app and the background job share its lock. */
    @JvmStatic
    fun vault(context: Context): TokenVault =
        vault ?: synchronized(this) {
            vault ?: Credentials(context.applicationContext).let { credentials ->
                TokenVault(credentials) { refreshToken ->
                    val server = credentials.server.orEmpty()
                    val device = credentials.deviceId.orEmpty()
                    if (server.isEmpty() || device.isEmpty()) {
                        Response(0, "")
                    } else {
                        HealthLogHttp(server, device).refresh(refreshToken)
                    }
                }
            }.also { vault = it }
        }

    // The app's keychain on Android (app/sessionvault_android.cpp): the refresh token.

    @JvmStatic
    fun refreshToken(context: Context): String = vault(context).refreshToken().orEmpty()

    /** After a sign-in, or the app keeping the token a renewal gave it (then nothing changes). */
    @JvmStatic
    fun begin(context: Context, refreshToken: String) {
        vault(context).begin(refreshToken)
    }

    @JvmStatic
    fun endSession(context: Context) {
        vault(context).forget()
    }

    /**
     * The app's renewal (blocks; call off the UI thread). Answers like POST /api/auth/refresh:
     * {"status": 200, "body": {"data": {token, tokenExpiresAt, refreshToken}}}, or the
     * server's refusal, or status 0 for no answer.
     */
    @JvmStatic
    fun renewJson(context: Context, stale: String): String {
        val answer = vault(context).current(stale.ifEmpty { null })
        val (status, body) = when (answer) {
            is TokenVault.Answer.Ok -> 200 to JSONObject().put("data", JSONObject()
                .put("token", answer.pair.access)
                .put("tokenExpiresAt", answer.pair.expires.toString())
                .put("refreshToken", answer.pair.refresh)).toString()
            is TokenVault.Answer.Refused -> answer.response.status to answer.response.body
            is TokenVault.Answer.Unavailable -> answer.response.status to answer.response.body
        }
        return JSONObject().put("status", status).put("body", body).toString()
    }

    @JvmStatic
    fun server(context: Context): String = Credentials(context).server ?: ""

    @JvmStatic
    fun configured(context: Context): Boolean = Credentials(context).complete()

    /**
     * Opens Health Connect's permission screen; the result comes to the activity. From
     * Android 14 the health permissions are runtime permissions. Not Health Connect's result
     * contract: its intent needs a ComponentActivity, and Qt's activity is a plain one.
     */
    @JvmStatic
    fun requestPermissions(activity: Activity) {
        activity.requestPermissions(READ_PERMISSIONS.toTypedArray(), PERMISSION_REQUEST)
    }

    /**
     * JSON: {"granted": [...], "missing": [...], "optional": [...], "notifications": bool}, missing the required ones
     * still to allow, optional the others; blocks briefly, call off the UI thread.
     */
    @JvmStatic
    fun permissionsJson(context: Context): String {
        val notifications = context.checkSelfPermission(NOTIFICATIONS) == PackageManager.PERMISSION_GRANTED
        if (!available(context)) {
            return JSONObject().put("available", false).put("notifications", notifications).toString()
        }
        val granted = runBlocking {
            HealthConnectClient.getOrCreate(context).permissionController.getGrantedPermissions()
        }
        return permissionState(granted).put("available", true).put("notifications", notifications).toString()
    }

    /**
     * Asks whether Kladde may notify (LF-04). Refused twice, Android asks no more: then the
     * app's page in the settings opens.
     */
    @JvmStatic
    fun requestNotifications(activity: Activity) {
        val prefs = activity.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        if (prefs.getBoolean(KEY_ASKED, false) && !activity.shouldShowRequestPermissionRationale(NOTIFICATIONS)) {
            activity.startActivity(Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS)
                .putExtra(Settings.EXTRA_APP_PACKAGE, activity.packageName))
            return
        }
        prefs.edit().putBoolean(KEY_ASKED, true).apply()
        activity.requestPermissions(arrayOf(NOTIFICATIONS), PERMISSION_REQUEST)
    }

    fun permissionState(granted: Set<String>): JSONObject = JSONObject()
        .put("granted", JSONArray(granted.intersect(READ_PERMISSIONS).sorted()))
        .put("missing", JSONArray((REQUIRED - granted).sorted()))
        .put("optional", JSONArray((OPTIONAL - granted).sorted()))

    /** JSON: {"interval": {"min", "max", "step"}, "backfill": {"min", "max"}}, minutes and days. */
    @JvmStatic
    fun limitsJson(): String = JSONObject()
        .put("interval", JSONObject().put("min", MIN_INTERVAL).put("max", MAX_INTERVAL).put("step", INTERVAL_STEP))
        .put("backfill", JSONObject().put("min", MIN_BACKFILL).put("max", MAX_BACKFILL))
        .toString()

    /** Starts or updates the periodic background sync (LF-13). */
    @JvmStatic
    fun schedule(context: Context, intervalMinutes: Long) {
        val minutes = intervalMinutes.coerceIn(MIN_INTERVAL, MAX_INTERVAL)
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putLong(KEY_INTERVAL, minutes).apply()
        val request = PeriodicWorkRequestBuilder<SyncWorker>(minutes, TimeUnit.MINUTES)
            .setConstraints(Constraints.Builder().setRequiredNetworkType(NetworkType.CONNECTED).build())
            .setInputData(workDataOf(SyncWorker.KEY_TRIGGER to Trigger.BACKGROUND.wire))
            .build()
        WorkManager.getInstance(context).enqueueUniquePeriodicWork(PERIODIC, ExistingPeriodicWorkPolicy.UPDATE, request)
    }

    @JvmStatic
    fun intervalMinutes(context: Context): Long =
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getLong(KEY_INTERVAL, DEFAULT_INTERVAL)
            .coerceIn(MIN_INTERVAL, MAX_INTERVAL)

    @JvmStatic
    fun syncNow(context: Context) = runOnce(context, SyncWorker.Reach.CHANGES, ExistingWorkPolicy.KEEP)

    private fun runOnce(context: Context, reach: SyncWorker.Reach, policy: ExistingWorkPolicy) {
        val request = OneTimeWorkRequestBuilder<SyncWorker>()
            .setInputData(workDataOf(SyncWorker.KEY_TRIGGER to Trigger.MANUAL.wire, SyncWorker.KEY_REACH to reach.name))
            .build()
        WorkManager.getInstance(context).enqueueUniqueWork(ONCE, policy, request)
    }

    /** How far the first sync reaches back (LF-11). */
    @JvmStatic
    fun backfillDays(context: Context): Long =
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).getLong(KEY_BACKFILL, DEFAULT_BACKFILL)
            .coerceIn(MIN_BACKFILL, MAX_BACKFILL)

    @JvmStatic
    fun setBackfillDays(context: Context, days: Long) {
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putLong(KEY_BACKFILL, days.coerceIn(MIN_BACKFILL, MAX_BACKFILL)).apply()
    }

    /** The status page's data (LF-24) as JSON. */
    @JvmStatic
    fun statusJson(context: Context): String = SqliteQueueStore(context).use { store ->
        val status = store.status()
        JSONObject()
            .put("lastRun", status.lastRun?.toString() ?: JSONObject.NULL)
            .put("lastSuccess", status.lastSuccess?.toString() ?: JSONObject.NULL)
            .put("lastError", status.lastError ?: JSONObject.NULL)
            .put("uploaded", status.uploaded)
            .put("pending", store.pendingCount())
            .put("running", running(context))
            .put("kinds", kindsJson(store))
            .put("now", Instant.now().toString())
            .toString()
    }

    /** Per kind: when it last brought data, what waits, what went wrong. Nothing of it: left out. */
    fun kindsJson(store: QueueStore): JSONArray {
        val seen = store.lastSeen()
        val silent = SyncRunner.silentKinds(seen)
        val errors = store.status().let { it.refused + it.errors }
        val waiting = store.waiting()
        return JSONArray(Topic.entries.mapNotNull { topic ->
            val last = topic.kinds.mapNotNull { seen[it] }.maxOrNull()
            // A source that could not be read names kinds the user may never have had.
            if (last == null && topic !in waiting) {
                return@mapNotNull null
            }
            JSONObject()
                .put("kind", topic.key)
                .put("lastSeen", last?.toString() ?: JSONObject.NULL)
                .put("waiting", waiting[topic] ?: 0)
                .put("error", errors[topic] ?: JSONObject.NULL)
                .put("silent", topic.kinds.any { it in silent })
        })
    }

    /** A run under way, or one asked for with "sync now" that has not started yet. */
    private fun running(context: Context): Boolean {
        val work = WorkManager.getInstance(context)
        val (now, periodic) = runBlocking {
            work.getWorkInfosForUniqueWorkFlow(ONCE).first() to work.getWorkInfosForUniqueWorkFlow(PERIODIC).first()
        }
        return now.any { it.state == WorkInfo.State.RUNNING || it.state == WorkInfo.State.ENQUEUED }
            || periodic.any { it.state == WorkInfo.State.RUNNING }
    }

    /**
     * Sign-out: stop the background work and drop everything queued or
     * remembered for this account. Signing in again reads the backfill window anew.
     */
    @JvmStatic
    fun forget(context: Context) {
        val work = WorkManager.getInstance(context)
        work.cancelUniqueWork(PERIODIC)
        work.cancelUniqueWork(ONCE)
        // Not the vault: the session ends it (endSession) after reading the token to revoke;
        // the app calls this on its UI thread, where the vault's lock may wait a minute.
        context.deleteDatabase(SqliteQueueStore.NAME)
        StallNotice(context).reset()
    }

    /**
     * Per [Ranked] kind (by key), the apps that wrote it within the backfill window (readings: at most
     * [READINGS_LOOK]), in the
     * user's order, with their names: `{"sleep": [{"app": "coredevices.coreapp", "label":
     * "Pebble"}, …], "workouts": […], "readings": […]}`. A kind not allowed has none. Reads Health Connect.
     */
    @JvmStatic
    fun appsJson(context: Context): String {
        if (!available(context)) {
            return JSONObject().toString()
        }
        val client = HealthConnectClient.getOrCreate(context)
        val order = AppOrder(context)
        val now = Instant.now()
        val start = now.minus(Duration.ofDays(backfillDays(context)))
        val out = JSONObject()

        runBlocking {
            val granted = runCatching { client.permissionController.getGrantedPermissions() }.getOrDefault(emptySet())
            for (kind in Ranked.entries) {
                val allowed = kind.types.filter { HealthPermission.getReadPermission(it) in granted }.toSet()
                val seen = if (allowed.isEmpty()) emptySet() else runCatching { appsOf(kind, allowed, client, start, now) }.getOrDefault(emptySet())
                out.put(kind.key, JSONArray(AppOrder.shown(order.of(kind).current, seen).map {
                    JSONObject().put("app", it).put("label", labelOf(context.packageManager, it))
                }))
            }
        }
        return out.toString()
    }

    /** The order of the apps the app showed for [kind] (a Ranked key), comma separated. */
    @JvmStatic
    fun setAppOrder(context: Context, kind: String, apps: String) {
        val ranked = Ranked.entries.firstOrNull { it.key == kind } ?: return
        val order = AppOrder(context)
        order.set(ranked, AppOrder.stored(order.of(ranked).current, apps.split(",").filter { it.isNotEmpty() }), Instant.now())
    }

    private suspend fun appsOf(kind: Ranked, allowed: Set<KClass<out Record>>, client: HealthConnectClient, start: Instant, now: Instant): Set<String> = when (kind) {
        Ranked.SLEEP -> SleepSource(client).apps(start, now)
        Ranked.WORKOUTS -> WorkoutSource(client).apps(start, now)
        // Many a day (SpO₂): the last month tells who writes.
        Ranked.READINGS -> ReadingSource(client, allowed).apps(maxOf(start, now - READINGS_LOOK), now)
    }

    /** The app's name as the launcher shows it; the package where Android does not say. */
    private fun labelOf(pm: PackageManager, app: String): String =
        runCatching { pm.getApplicationLabel(pm.getApplicationInfo(app, 0)).toString() }.getOrDefault(app)

    /** The next sync reads the backfill window again (the server dedups). */
    @JvmStatic
    fun readAgain(context: Context) {
        SqliteQueueStore(context).use { it.resetCursor() }
    }

    /**
     * Read the backfill window again at once, after a run under way (the server dedups). The job
     * itself asks for it: the queue's database stays off the UI thread.
     */
    @JvmStatic
    fun resync(context: Context) {
        runOnce(context, SyncWorker.Reach.WINDOW, ExistingWorkPolicy.APPEND_OR_REPLACE)
    }
}
