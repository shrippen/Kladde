package de.arianw.kladde.sync

import android.content.Context
import org.json.JSONObject
import java.time.Instant

/**
 * Server address, the app's device id and the session's token pair (LF-01, LF-02). The pair
 * is encrypted with an AES key that lives in the Android Keystore and never leaves it; the
 * preferences hold only ciphertext. TokenVault is the only one that reads and writes it.
 */
class Credentials(context: Context) : TokenVault.Store {

    private val prefs = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    private val seal = Seal.keystore(ALIAS)

    var server: String?
        get() = prefs.getString(KEY_SERVER, null)
        set(value) {
            prefs.edit().putString(KEY_SERVER, value).apply()
        }

    /** X-Device-Id of the app's sign-in: HealthLog refuses a renewal from another device. */
    var deviceId: String?
        get() = prefs.getString(KEY_DEVICE, null)
        set(value) {
            prefs.edit().putString(KEY_DEVICE, value).apply()
        }

    override fun load(): TokenPair? {
        val json = JSONObject(seal.open(prefs.getString(KEY_PAIR, null) ?: return null))
        return TokenPair(json.getString("access"), Instant.parse(json.getString("expires")), json.getString("refresh"))
    }

    override fun save(pair: TokenPair) {
        val json = JSONObject().put("access", pair.access).put("expires", pair.expires.toString()).put("refresh", pair.refresh)
        prefs.edit().putString(KEY_PAIR, seal.close(json.toString())).commit()
    }

    override fun clear() {
        prefs.edit().remove(KEY_PAIR).commit()
    }

    fun complete(): Boolean = !server.isNullOrEmpty() && !deviceId.isNullOrEmpty() && prefs.contains(KEY_PAIR)

    private companion object {
        const val PREFS = "kladde-sync"
        const val KEY_SERVER = "server"
        const val KEY_DEVICE = "deviceId"
        const val KEY_PAIR = "session.sealed"
        const val ALIAS = "kladde-token"
    }
}
