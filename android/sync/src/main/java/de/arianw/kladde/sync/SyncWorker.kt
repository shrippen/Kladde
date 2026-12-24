package de.arianw.kladde.sync

import android.content.Context
import androidx.health.connect.client.HealthConnectClient
import androidx.health.connect.client.permission.HealthPermission
import androidx.health.connect.client.records.ExerciseSessionRecord
import androidx.health.connect.client.records.SleepSessionRecord
import androidx.work.CoroutineWorker
import androidx.work.WorkerParameters
import kotlinx.coroutines.sync.Mutex
import kotlinx.coroutines.sync.withLock
import java.time.Instant

/**
 * One background or manual sync (LF-13). Retries come from the queue's own backoff. The
 * periodic and the manual one are separate jobs: the second waits for the first, or one could
 * store a cursor the other has just reset.
 */
class SyncWorker(context: Context, params: WorkerParameters) : CoroutineWorker(context, params) {

    override suspend fun doWork(): Result = oneAtATime.withLock {
        // Also after a run that broke off: it is no success either.
        try {
            sync()
        } finally {
            tellStall()
        }
    }

    /** A server set but no session left: the server ended it, a sign-out would have stopped this job. */
    private fun tellStall() {
        val credentials = Credentials(applicationContext)
        if (isStopped || credentials.server.isNullOrEmpty()) {
            return
        }
        val session = if (credentials.complete()) SessionState.OPEN else SessionState.ENDED
        val lastSuccess = SqliteQueueStore(applicationContext).use { it.status().lastSuccess }
        StallNotice(applicationContext).check(session, lastSuccess, Instant.now())
    }

    private suspend fun sync(): Result {
        val credentials = Credentials(applicationContext)
        if (!credentials.complete()) {
            return Result.success()
        }
        // The app's session, renewed in the vault when it runs out (owner: no token of its own).
        val http = HealthLogHttp(credentials.server!!, credentials.deviceId!!)
        val vault = KladdeSync.vault(applicationContext)
        // Only this session's token: after a sign-out and in, the rest of this run is refused.
        val session = vault.session()
        val transport = SessionTransport({ stale -> vault.current(stale, session = session) }, http::postBatch, http::version, http::get)
        if (HealthConnectClient.getSdkStatus(applicationContext) != HealthConnectClient.SDK_AVAILABLE) {
            return Result.success()
        }

        val trigger = Trigger.entries.firstOrNull { it.wire == inputData.getString(KEY_TRIGGER) } ?: Trigger.BACKGROUND
        val store = SqliteQueueStore(applicationContext)
        val client = HealthConnectClient.getOrCreate(applicationContext)
        // Asked when it reads, after the mark to read again: days chosen meanwhile count.
        val backfill = { KladdeSync.backfillDays(applicationContext) }
        // Trainings only once allowed: an update to 0.2 asks for the new permission in the app.
        val exercise = HealthPermission.getReadPermission(ExerciseSessionRecord::class)
        // Not asked (Health Connect busy): nothing read this run, the queue still goes.
        val granted = runCatching { client.permissionController.getGrantedPermissions() }.getOrDefault(emptySet())
        val order = AppOrder(applicationContext)
        val stats = WorkoutSource.OPTIONAL_STATS.filter { HealthPermission.getReadPermission(it) in granted }.toSet()
        val workouts = WorkoutSource(client, order.of(Ranked.WORKOUTS), stats).takeIf { exercise in granted }
        val sleep = SleepSource(client, order.of(Ranked.SLEEP)).takeIf { HealthPermission.getReadPermission(SleepSessionRecord::class) in granted }
        val source = DayTotalSource(client, (DayTotalSource.TYPES + DayTotalSource.OPTIONAL_TYPES).filter { HealthPermission.getReadPermission(it) in granted }.toSet())
        val allowed = ReadingSource.TYPES.filter { HealthPermission.getReadPermission(it) in granted }.toSet()
        val readings = ReadingSource(client, allowed, order.of(Ranked.READINGS)).takeIf { allowed.isNotEmpty() }

        store.use {
            if (inputData.getString(KEY_REACH) == Reach.WINDOW.name) {
                it.resetCursor()
            }
            SyncRunner(it, transport).run({ cursor, zone, now ->
                source.read(cursor, zone, backfill(), it::daysOf, now)
            }, trigger, readings = readings?.let { r ->
                SyncRunner.Reader { cursor, zone, now -> r.read(cursor, zone, backfill(), now, it::sentOf) }
            }, sleep = sleep?.let { s ->
                SyncRunner.SinceReader { cursor, since, zone, now -> s.read(cursor, since, zone, backfill(), now, it::daysOf) }
            }, workouts = workouts?.let { w ->
                SyncRunner.SinceReader { cursor, since, zone, now -> w.read(cursor, since, zone, backfill(), now, it::daysOf) }
            })
        }
        return Result.success()
    }

    /** How far a run reads: what changed since the last one, or the whole backfill window. */
    enum class Reach { CHANGES, WINDOW }

    companion object {
        const val KEY_TRIGGER = "trigger"
        const val KEY_REACH = "reach"
        private val oneAtATime = Mutex()
    }
}
