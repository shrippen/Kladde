package de.arianw.kladde.sync

import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

/**
 * HealthLog over HTTPS as the app talks to it: a native client (X-Client-Type, not a
 * browser's user agent) with the app's device id, so the session's tokens work here too.
 */
class HealthLogHttp(server: String, private val deviceId: String) : TokenVault.Refresher {

    private val base = server.trimEnd('/')

    /** To the target's batch endpoint with the session's access token. */
    fun postBatch(access: String, target: Target, body: String, key: String): Response =
        send(target.method, target.path, body, mapOf("Authorization" to "Bearer $access", "Idempotency-Key" to key))

    fun get(access: String, path: String): Response = send("GET", path, null, mapOf("Authorization" to "Bearer $access"))

    override fun refresh(refreshToken: String): Response =
        try {
            send("POST", REFRESH_PATH, org.json.JSONObject().put("refreshToken", refreshToken).toString(), emptyMap())
        } catch (e: IOException) {
            noAnswer(e)
        }

    /** Public: no session needed. */
    fun version(): Response = send("GET", VERSION_PATH, null, emptyMap())

    private fun send(method: String, path: String, body: String?, headers: Map<String, String>): Response {
        val url = URL(base + path)
        if (url.protocol != "https") {
            throw IOException("not https: $base")
        }
        val c = url.openConnection() as HttpURLConnection
        try {
            c.requestMethod = method
            c.connectTimeout = TIMEOUT_MS
            c.readTimeout = TIMEOUT_MS
            c.doOutput = body != null
            c.setRequestProperty("Content-Type", "application/json")
            c.setRequestProperty("Accept", "application/json")
            c.setRequestProperty("X-Client-Type", "native")
            c.setRequestProperty("User-Agent", USER_AGENT)
            c.setRequestProperty("X-Device-Id", deviceId)
            headers.forEach { (k, v) -> c.setRequestProperty(k, v) }
            body?.let { text -> c.outputStream.use { it.write(text.toByteArray()) } }

            val status = c.responseCode
            val stream = if (status >= 400) c.errorStream else c.inputStream
            val text = stream?.bufferedReader()?.use { it.readText() } ?: ""
            return Response(status, text)
        } finally {
            c.disconnect()
        }
    }

    private companion object {
        const val REFRESH_PATH = "/api/auth/refresh"
        const val VERSION_PATH = "/api/version"
        const val TIMEOUT_MS = 30_000
        // Never "Mozilla/…": HealthLog takes that for a browser and refuses its refresh.
        const val USER_AGENT = "Kladde"
    }
}

/**
 * Speaks with the session's access token from the vault. A 401 means the token was
 * renewed elsewhere or ran out: ask the vault once more (never the same token) and repeat.
 */
class SessionTransport(
    private val access: (stale: String?) -> TokenVault.Answer,
    private val send: (access: String, target: Target, body: String, key: String) -> Response,
    private val askVersion: () -> Response,
    private val ask: (access: String, path: String) -> Response,
) : Transport {

    override fun version(): Response = askVersion()

    override fun postBatch(target: Target, body: String, key: String): Response = authorized { send(it, target, body, key) }

    override fun get(path: String): Response = authorized { ask(it, path) }

    private fun authorized(call: (access: String) -> Response): Response {
        var stale: String? = null
        repeat(2) {
            val token = when (val answer = access(stale)) {
                is TokenVault.Answer.Ok -> answer.pair.access
                is TokenVault.Answer.Refused -> return Response(HTTP_UNAUTHORIZED, answer.response.body)
                is TokenVault.Answer.Unavailable -> return Response(0, answer.response.body)
            }
            val response = call(token)
            if (response.status != HTTP_UNAUTHORIZED) {
                return response
            }
            stale = token
        }
        return Response(HTTP_UNAUTHORIZED, "")
    }

    private companion object {
        const val HTTP_UNAUTHORIZED = 401
    }
}
