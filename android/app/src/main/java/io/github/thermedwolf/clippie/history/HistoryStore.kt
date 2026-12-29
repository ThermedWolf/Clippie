package io.github.thermedwolf.clippie.history

import android.content.Context
import android.database.Cursor
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import android.util.Log
import androidx.core.content.contentValuesOf
import androidx.core.database.sqlite.transaction
import java.security.MessageDigest

/** One saved copy, with only the start of its text. */
data class Clip(val id: Long, val preview: String, val copiedAt: Long)

/**
 * The saved copies, in a database that only Clippie can read. They are encrypted, unless
 * the Keystore of this phone does not work: then they stay readable rather than being lost.
 */
class HistoryStore(context: Context, private val historyKeys: HistoryKeys = HistoryKeys()) :
    SQLiteOpenHelper(context, "history.db", null, ENCRYPTED_VERSION) {
    private var cipher: HistoryCipher? = null

    override fun onConfigure(database: SQLiteDatabase) {
        // Overwrites deleted copies in the file instead of only unlinking them.
        database.rawQuery("PRAGMA secure_delete = ON", null).use { it.moveToFirst() }
    }

    override fun onCreate(database: SQLiteDatabase) {
        database.execSQL(
            "CREATE TABLE clips (id INTEGER PRIMARY KEY AUTOINCREMENT, text TEXT NOT NULL," +
                " hash BLOB NOT NULL UNIQUE, copied_at INTEGER NOT NULL)",
        )
        database.execSQL("CREATE INDEX clips_by_time ON clips (copied_at DESC)")
        createSecret(database)
    }

    override fun onUpgrade(database: SQLiteDatabase, oldVersion: Int, newVersion: Int) = createSecret(database)

    /** Holds the locked keys, or nothing while the history is still readable. */
    private fun createSecret(database: SQLiteDatabase) = database.execSQL("CREATE TABLE secret (wrapped BLOB NOT NULL)")

    /** Also encrypts what was saved before, by an older version or while the Keystore did not work. */
    override fun onOpen(database: SQLiteDatabase) {
        if (database.isReadOnly || wrappedKeys(database) != null)
            return
        val made = try {
            historyKeys.make()
        } catch (error: HistoryKeyException) {
            Log.w("Clippie", "the history is not encrypted", error)
            return // Tried again at the next start.
        }
        val keys = HistoryCipher(made.keys)
        database.transaction {
            encryptAll(this, keys)
            insertOrThrow("secret", null, contentValuesOf("wrapped" to made.wrapped))
        }
        cipher = keys
        // Leaves nothing readable in unused parts of the file.
        database.execSQL("VACUUM")
    }

    private fun encryptAll(database: SQLiteDatabase, keys: HistoryCipher) =
        database.rawQuery("SELECT id, text FROM clips", null).use { rows ->
            while (rows.moveToNext()) {
                val text = rows.getString(1)
                val values = contentValuesOf("text" to keys.encrypt(text), "hash" to keys.hash(text))
                database.update("clips", values, "id = ?", arrayOf(rows.getString(0)))
            }
        }

    private fun wrappedKeys(database: SQLiteDatabase): ByteArray? =
        database.rawQuery("SELECT wrapped FROM secret", null).use { if (it.moveToFirst()) it.getBlob(0) else null }

    /**
     * Null while the history is readable. Throws a [HistoryKeyException] when it is encrypted
     * and the Keystore does not give the keys; the history is then left as it is.
     */
    private fun cipher(database: SQLiteDatabase): HistoryCipher? =
        cipher ?: wrappedKeys(database)?.let { HistoryCipher(historyKeys.open(it)) }?.also { cipher = it }

    private fun savedText(rows: Cursor, column: Int, keys: HistoryCipher?): String? =
        if (keys == null) rows.getString(column) else keys.decrypt(rows.getBlob(column))

    /** Copying the same text again moves it to the front. */
    fun add(text: String) {
        val database = writableDatabase
        val keys = cipher(database)
        val hash = keys?.hash(text) ?: MessageDigest.getInstance("SHA-256").digest(text.toByteArray())
        val saved: Any = keys?.encrypt(text) ?: text
        database.transaction {
            // Strictly increasing, so two copies within one millisecond keep their order.
            val copiedAt = maxOf(System.currentTimeMillis(), newestCopy(this) + 1)
            execSQL("DELETE FROM clips WHERE hash = ?", arrayOf(hash))
            insertOrThrow("clips", null, contentValuesOf("text" to saved, "hash" to hash, "copied_at" to copiedAt))
            execSQL("DELETE FROM clips WHERE id NOT IN (SELECT id FROM clips ORDER BY copied_at DESC LIMIT $MOST_CLIPS)")
        }
    }

    private fun newestCopy(database: SQLiteDatabase): Long =
        database.rawQuery("SELECT max(copied_at) FROM clips", null).use { if (it.moveToFirst()) it.getLong(0) else 0 }

    /** Newest first, and only what was copied after [cutoff]. */
    fun recent(cutoff: Long): List<Clip> {
        val database = readableDatabase
        val keys = cipher(database)
        return database.rawQuery(
            "SELECT id, text, copied_at FROM clips WHERE copied_at > ? ORDER BY copied_at DESC",
            arrayOf(cutoff.toString()),
        ).use { rows ->
            buildList {
                while (rows.moveToNext()) {
                    val text = savedText(rows, 1, keys) ?: continue
                    add(Clip(rows.getLong(0), previewOf(text), rows.getLong(2)))
                }
            }
        }
    }

    fun text(id: Long): String? {
        val database = readableDatabase
        val keys = cipher(database)
        return database.rawQuery("SELECT text FROM clips WHERE id = ?", arrayOf(id.toString()))
            .use { if (it.moveToFirst()) savedText(it, 0, keys) else null }
    }

    /** Never half of a character that takes two. */
    private fun previewOf(text: String): String {
        val start = text.take(PREVIEW_LENGTH)
        val whole = if (start.length < text.length && start.last().isHighSurrogate()) start.dropLast(1) else start
        return whole.trim()
    }

    fun removeUntil(cutoff: Long) {
        writableDatabase.execSQL("DELETE FROM clips WHERE copied_at <= ?", arrayOf(cutoff))
    }

    private companion object {
        const val ENCRYPTED_VERSION = 2
        const val MOST_CLIPS = 500
        const val PREVIEW_LENGTH = 300
    }
}
