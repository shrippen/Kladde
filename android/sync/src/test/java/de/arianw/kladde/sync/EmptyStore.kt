package de.arianw.kladde.sync

import android.content.Context
import android.content.ContextWrapper
import androidx.test.core.app.ApplicationProvider
import java.io.File
import javax.crypto.KeyGenerator

/** A seal with a key of its own; the JVM has no Android Keystore. */
fun testSeal(): Seal {
    val key = KeyGenerator.getInstance("AES").apply { init(256) }.generateKey()
    return Seal { key }
}

/** The phone's queue (Robolectric's SQLite on the JVM), empty each time. */
fun emptyStore(context: Context = ApplicationProvider.getApplicationContext()): SqliteQueueStore {
    context.deleteDatabase(SqliteQueueStore.NAME)
    return SqliteQueueStore(context, testSeal())
}

/** The empty queue of a second phone, beside the first one's. */
fun otherPhonesStore(): SqliteQueueStore = emptyStore(object : ContextWrapper(ApplicationProvider.getApplicationContext()) {
    override fun getDatabasePath(name: String): File = super.getDatabasePath("other-$name")
    override fun deleteDatabase(name: String): Boolean = super.deleteDatabase("other-$name")
})
