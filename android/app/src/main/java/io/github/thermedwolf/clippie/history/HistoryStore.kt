package io.github.thermedwolf.clippie.history

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import android.util.Log
import androidx.core.content.contentValuesOf
import androidx.core.database.sqlite.transaction
import java.security.GeneralSecurityException
import java.security.SecureRandom

/** One saved copy, with only the start of its text. */
data class Clip(val id: Long, val preview: String, val copiedAt: Long)

/** The saved copies, encrypted, in a database that only Clippie can read. */
class HistoryStore(context: Context) : SQLiteOpenHelper(context, "history.db", null, ENCRYPTED_VERSION) {
    private var cipher: HistoryCipher? = null
    private var compact = false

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
        addKeys(database)
    }

    /** Encrypts the history of a version that saved it readable. */
    override fun onUpgrade(database: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        val keys = addKeys(database)
        database.rawQuery("SELECT id, text FROM clips", null).use { rows ->
            while (rows.moveToNext()) {
                val text = rows.getString(1)
                val values = contentValuesOf("text" to keys.encrypt(text), "hash" to keys.hash(text))
                database.update("clips", values, "id = ?", arrayOf(rows.getString(0)))
            }
        }
        compact = true
    }

    override fun onOpen(database: SQLiteDatabase) {
        // Leaves nothing readable in unused parts of the file. Not possible during the upgrade.
        if (compact)
            database.execSQL("VACUUM")
        compact = false
    }

    private fun addKeys(database: SQLiteDatabase): HistoryCipher {
        val keys = ByteArray(HistoryCipher.KEY_LENGTH).also { SecureRandom().nextBytes(it) }
        database.execSQL("CREATE TABLE secret (wrapped BLOB NOT NULL)")
        database.insertOrThrow("secret", null, contentValuesOf("wrapped" to KeyWrapper.wrap(keys)))
        return HistoryCipher(keys).also { cipher = it }
    }

    /** Null while the Keystore does not give the key; the history is then left as it is. */
    private fun cipher(database: SQLiteDatabase): HistoryCipher? = cipher ?: try {
        database.rawQuery("SELECT wrapped FROM secret", null).use {
            check(it.moveToFirst()) { "the history has no key" }
            HistoryCipher(KeyWrapper.unwrap(it.getBlob(0))).also { opened -> cipher = opened }
        }
    } catch (error: GeneralSecurityException) {
        Log.w("Clippie", "the history cannot be opened", error)
        null
    } catch (error: IllegalStateException) {
        Log.w("Clippie", "the history cannot be opened", error)
        null
    }

    /** Copying the same text again moves it to the front. */
    fun add(text: String) {
        val database = writableDatabase
        val keys = cipher(database) ?: return
        val hash = keys.hash(text)
        database.transaction {
            // Strictly increasing, so two copies within one millisecond keep their order.
            val copiedAt = maxOf(System.currentTimeMillis(), newestCopy(this) + 1)
            execSQL("DELETE FROM clips WHERE hash = ?", arrayOf(hash))
            insertOrThrow("clips", null, contentValuesOf("text" to keys.encrypt(text), "hash" to hash, "copied_at" to copiedAt))
            execSQL("DELETE FROM clips WHERE id NOT IN (SELECT id FROM clips ORDER BY copied_at DESC LIMIT $MOST_CLIPS)")
        }
    }

    private fun newestCopy(database: SQLiteDatabase): Long =
        database.rawQuery("SELECT max(copied_at) FROM clips", null).use { if (it.moveToFirst()) it.getLong(0) else 0 }

    /** Newest first, and only what was copied after [cutoff]. */
    fun recent(cutoff: Long): List<Clip> {
        val database = readableDatabase
        val keys = cipher(database) ?: return emptyList()
        return database.rawQuery(
            "SELECT id, text, copied_at FROM clips WHERE copied_at > ? ORDER BY copied_at DESC",
            arrayOf(cutoff.toString()),
        ).use { rows ->
            buildList {
                while (rows.moveToNext()) {
                    val text = keys.decrypt(rows.getBlob(1)) ?: continue
                    add(Clip(rows.getLong(0), previewOf(text), rows.getLong(2)))
                }
            }
        }
    }

    fun text(id: Long): String? {
        val database = readableDatabase
        val keys = cipher(database) ?: return null
        return database.rawQuery("SELECT text FROM clips WHERE id = ?", arrayOf(id.toString()))
            .use { if (it.moveToFirst()) keys.decrypt(it.getBlob(0)) else null }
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
