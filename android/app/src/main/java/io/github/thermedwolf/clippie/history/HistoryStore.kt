package io.github.thermedwolf.clippie.history

import android.content.Context
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import androidx.core.content.contentValuesOf
import androidx.core.database.sqlite.transaction
import java.security.MessageDigest

/** One saved copy, with only the start of its text. */
data class Clip(val id: Long, val preview: String, val copiedAt: Long)

/** The saved copies, in a database that only Clippie can read. */
class HistoryStore(context: Context) : SQLiteOpenHelper(context, "history.db", null, 1) {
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
    }

    override fun onUpgrade(database: SQLiteDatabase, oldVersion: Int, newVersion: Int) = Unit

    /** Copying the same text again moves it to the front. */
    fun add(text: String) {
        val hash = MessageDigest.getInstance("SHA-256").digest(text.toByteArray())
        writableDatabase.transaction {
            // Strictly increasing, so two copies within one millisecond keep their order.
            val copiedAt = maxOf(System.currentTimeMillis(), newestCopy(this) + 1)
            execSQL("DELETE FROM clips WHERE hash = ?", arrayOf(hash))
            insertOrThrow("clips", null, contentValuesOf("text" to text, "hash" to hash, "copied_at" to copiedAt))
            execSQL("DELETE FROM clips WHERE id NOT IN (SELECT id FROM clips ORDER BY copied_at DESC LIMIT $MOST_CLIPS)")
        }
    }

    private fun newestCopy(database: SQLiteDatabase): Long =
        database.rawQuery("SELECT max(copied_at) FROM clips", null).use { if (it.moveToFirst()) it.getLong(0) else 0 }

    /** Newest first, and only what was copied after [cutoff]. */
    fun recent(cutoff: Long): List<Clip> = readableDatabase.rawQuery(
        "SELECT id, substr(text, 1, $PREVIEW_LENGTH), copied_at FROM clips WHERE copied_at > ? ORDER BY copied_at DESC",
        arrayOf(cutoff.toString()),
    ).use { rows ->
        buildList {
            while (rows.moveToNext())
                add(Clip(rows.getLong(0), rows.getString(1).trim(), rows.getLong(2)))
        }
    }

    fun text(id: Long): String? = readableDatabase.rawQuery("SELECT text FROM clips WHERE id = ?", arrayOf(id.toString()))
        .use { if (it.moveToFirst()) it.getString(0) else null }

    fun removeUntil(cutoff: Long) {
        writableDatabase.execSQL("DELETE FROM clips WHERE copied_at <= ?", arrayOf(cutoff))
    }

    private companion object {
        const val MOST_CLIPS = 500
        const val PREVIEW_LENGTH = 300
    }
}
