package de.arianw.kladde.sync

/**
 * What [SyncStatus.lastError] holds: a code, then its details, separated by `|`; the last field
 * takes the rest. The app makes the sentence (app/errors.cpp, Errors::describeSync).
 * Example: `sync.http|401|auth.expired`.
 */
internal object SyncError {
    /** No detail: an IOException's text names the server (NF-12). */
    const val OFFLINE = "sync.offline"
    /** The server's certificate was refused: trying again does not help. */
    const val CERTIFICATE = "sync.certificate"
    const val WAITING = "sync.waiting"
    const val QUEUE_LOST = "sync.queue_lost"

    /** [code]: HealthLog's errorCode, where it sends one. */
    fun http(status: Int, code: String?) = of("sync.http", "$status", code.orEmpty())
    fun permission(detail: String?) = of("sync.permission", detail.orEmpty())
    fun healthConnect(e: Exception) = of("sync.health_connect", named(e))
    fun keystore(e: Exception) = of("sync.keystore", named(e))
    fun tooOld(version: String, needed: String) = of("sync.too_old", version, needed)
    fun entriesFailed(count: Int) = of("sync.entries_failed", "$count")

    /** "IllegalStateException: rate limited", or the name alone. */
    private fun named(e: Exception) = "${e.javaClass.simpleName}: ${e.message ?: ""}".trimEnd(' ', ':')

    /** A separator in any field but the last would shift the ones after it. */
    private fun of(code: String, vararg fields: String): String {
        val safe = fields.mapIndexed { i, field -> if (i < fields.lastIndex) field.replace('|', '/') else field }
        return (listOf(code) + safe).joinToString("|")
    }
}
