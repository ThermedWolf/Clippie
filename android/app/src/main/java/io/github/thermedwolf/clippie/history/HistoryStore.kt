package io.github.thermedwolf.clippie.history

import android.content.Context
import android.database.Cursor
import android.database.sqlite.SQLiteDatabase
import android.database.sqlite.SQLiteOpenHelper
import android.util.Log
import androidx.core.content.contentValuesOf
import androidx.core.database.sqlite.transaction
import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import java.io.File
import java.io.IOException
import java.security.MessageDigest
import java.util.UUID
import org.json.JSONArray
import org.json.JSONException

/**
 * The saved copies, in a database that only Clippie can read. They are encrypted, unless
 * the Keystore of this phone does not work: then texts stay readable rather than being lost,
 * and images are not saved. Android reads at most 2 MB of a row, so each image is a file of
 * its own in [pictures]. Of received files only their place in [received] is saved.
 */
class HistoryStore(
    context: Context, private val pictures: File, private val received: File, private val historyKeys: HistoryKeys = HistoryKeys(),
) : SQLiteOpenHelper(context, "history.db", null, FRIENDS_VERSION) {
    @Volatile private var cipher: HistoryCipher? = null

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
        addImages(database)
        addFriends(database)
    }

    override fun onUpgrade(database: SQLiteDatabase, oldVersion: Int, newVersion: Int) {
        if (oldVersion < ENCRYPTED_VERSION)
            createSecret(database)
        if (oldVersion < IMAGES_VERSION)
            addImages(database)
        if (oldVersion < FRIENDS_VERSION)
            addFriends(database)
    }

    /** Holds the locked keys, or nothing while the history is still readable. */
    private fun createSecret(database: SQLiteDatabase) = database.execSQL("CREATE TABLE secret (wrapped BLOB NOT NULL)")

    private fun addImages(database: SQLiteDatabase) {
        database.execSQL("ALTER TABLE clips ADD COLUMN kind INTEGER NOT NULL DEFAULT $TEXT")
        database.execSQL(
            "CREATE TABLE pictures (clip_id INTEGER PRIMARY KEY, file TEXT NOT NULL, preview BLOB NOT NULL," +
                " width INTEGER NOT NULL, height INTEGER NOT NULL, size INTEGER NOT NULL)",
        )
        database.execSQL(
            "CREATE TRIGGER picture_of_clip AFTER DELETE ON clips BEGIN DELETE FROM pictures WHERE clip_id = old.id; END",
        )
    }

    /** Marks what friends sent, which has limits of its own. */
    private fun addFriends(database: SQLiteDatabase) =
        database.execSQL("ALTER TABLE clips ADD COLUMN from_friend INTEGER NOT NULL DEFAULT 0")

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
    fun add(text: String, fromFriend: Boolean = false) = insert(text, TEXT, fromFriend)

    fun addFiles(files: List<File>, fromFriend: Boolean = false): Long =
        insert(JSONArray(files.map { it.relativeTo(received).path }).toString(), FILES, fromFriend)

    private fun insert(text: String, kind: Int, fromFriend: Boolean): Long {
        val database = writableDatabase
        val keys = cipher(database)
        val hash = keys?.hash(text) ?: MessageDigest.getInstance("SHA-256").digest(text.toByteArray())
        val saved: Any = keys?.encrypt(text) ?: text
        var id = 0L
        database.transaction {
            // What the user has already does not become a friend's.
            val ownRows = compileStatement("SELECT count(*) FROM clips WHERE hash = ? AND from_friend = 0").use {
                it.bindBlob(1, hash)
                it.simpleQueryForLong()
            }
            execSQL("DELETE FROM clips WHERE hash = ?", arrayOf(hash))
            id = insertClip(this, saved, hash, kind, fromFriend && ownRows == 0L)
            limit(this)
        }
        removeLoosePictures()
        return id
    }

    private fun insertClip(database: SQLiteDatabase, saved: Any, hash: ByteArray, kind: Int, fromFriend: Boolean): Long {
        val values = contentValuesOf(
            "text" to saved, "hash" to hash, "copied_at" to nextMoment(database), "kind" to kind, "from_friend" to if (fromFriend) 1 else 0,
        )
        return database.insertOrThrow("clips", null, values)
    }

    /** The same image again moves to the front. Null when images cannot be saved. */
    fun addImage(image: ClipImage, fromFriend: Boolean = false): Long? {
        val database = writableDatabase
        val keys = cipher(database) ?: return null // A screenshot can show anything.
        val hash = keys.hash(image.png)
        val known = database.rawQuery("SELECT id FROM clips WHERE hash = x'${hash.toHexString()}'", null)
            .use { if (it.moveToFirst()) it.getLong(0) else null }
        if (known != null) {
            if (fromFriend) touch(known) else moveToFront(known)
            return known
        }
        val name = UUID.randomUUID().toString()
        pictures.mkdirs()
        if (!ReceivedFiles.hasRoom(pictures, image.png.size.toLong()))
            return null
        try {
            File(pictures, name).writeBytes(keys.encrypt(image.png, "picture $name"))
        } catch (_: IOException) {
            removeLoosePictures()
            return null
        }
        var id = 0L
        database.transaction {
            id = insertClip(this, keys.encrypt(""), hash, IMAGE, fromFriend)
            val picture = contentValuesOf(
                "clip_id" to id, "file" to name, "preview" to keys.encrypt(image.preview, "preview $name"),
                "width" to image.width, "height" to image.height, "size" to image.png.size,
            )
            insertOrThrow("pictures", null, picture)
            limit(this)
        }
        removeLoosePictures()
        return id
    }

    /** The user picked it, so it is their own from then on. */
    fun moveToFront(id: Long) {
        touch(id)
        writableDatabase.execSQL("UPDATE clips SET from_friend = 0 WHERE id = ?", arrayOf(id))
    }

    private fun touch(id: Long) = writableDatabase.run {
        execSQL("UPDATE clips SET copied_at = ? WHERE id = ?", arrayOf(nextMoment(this), id))
    }

    /** Strictly increasing, so two copies within one millisecond keep their order. */
    private fun nextMoment(database: SQLiteDatabase): Long {
        val newest = database.rawQuery("SELECT max(copied_at) FROM clips", null).use { if (it.moveToFirst()) it.getLong(0) else 0 }
        return maxOf(System.currentTimeMillis(), newest + 1)
    }

    /** What friends sent gets a part of both limits on top of them, so it never pushes out the user's own copies. */
    private fun limit(database: SQLiteDatabase) {
        limit(database, "from_friend = 0", MOST_CLIPS, MOST_PICTURE_BYTES)
        limit(database, "from_friend = 1", MOST_CLIPS / FRIEND_SHARE, MOST_PICTURE_BYTES / FRIEND_SHARE)
    }

    /** The oldest go first, and never the newest copy. */
    private fun limit(database: SQLiteDatabase, which: String, mostClips: Int, mostBytes: Long) {
        database.execSQL(
            "DELETE FROM clips WHERE $which AND id NOT IN (SELECT id FROM clips WHERE $which ORDER BY copied_at DESC LIMIT $mostClips)",
        )
        val images = "SELECT id, size FROM pictures JOIN clips ON id = clip_id WHERE $which ORDER BY copied_at DESC"
        val tooMany = database.rawQuery(images, null).use {
            var total = 0L
            buildList {
                while (it.moveToNext()) {
                    total += it.getLong(1)
                    if (total > mostBytes)
                        add(it.getLong(0))
                }
            }
        }
        tooMany.forEach { database.execSQL("DELETE FROM clips WHERE id = ?", arrayOf(it)) }
    }

    /** Images that no copy belongs to: it was deleted, or Clippie ended while it was saved. */
    fun removeLoosePictures() {
        val names = pictures.list().orEmpty().toMutableSet()
        if (names.isEmpty())
            return
        readableDatabase.rawQuery("SELECT file FROM pictures", null).use {
            while (it.moveToNext())
                names -= it.getString(0)
        }
        names.forEach { File(pictures, it).delete() }
    }

    /** Newest first, and only what was copied after [cutoff]. Files that were removed go from the history too. */
    fun recent(cutoff: Long): List<Clip> {
        val gone = mutableListOf<Long>()
        val clips = select("copied_at > ?", cutoff) { rows, keys -> clipOf(rows, keys) ?: null.also { gone += rows.getLong(0) } }
        for (id in gone)
            writableDatabase.execSQL("DELETE FROM clips WHERE id = ? AND kind = $FILES", arrayOf(id))
        return clips.filterNotNull()
    }

    fun clip(id: Long): Clip? = select("clips.id = ?", id, ::clipOf).firstOrNull()

    private fun <T> select(condition: String, value: Long, read: (Cursor, HistoryCipher?) -> T): List<T> {
        val database = readableDatabase
        val keys = cipher(database)
        return database.rawQuery(
            "SELECT id, text, copied_at, kind, width, height, size FROM clips LEFT JOIN pictures ON clip_id = id" +
                " WHERE $condition ORDER BY copied_at DESC",
            arrayOf(value.toString()),
        ).use { rows ->
            buildList {
                while (rows.moveToNext())
                    add(read(rows, keys))
            }
        }
    }

    private fun clipOf(rows: Cursor, keys: HistoryCipher?): Clip? {
        val text = savedText(rows, 1, keys) ?: return null
        val id = rows.getLong(0)
        val copiedAt = rows.getLong(2)
        return when (rows.getInt(3)) {
            TEXT -> Clip(id, previewOf(text), copiedAt)
            IMAGE -> Clip(id, "", copiedAt, ClipContent.Image(rows.getInt(4), rows.getInt(5), rows.getLong(6)))
            FILES -> filesIn(text)?.let { files ->
                Clip(id, files.joinToString(", ") { it.name }, copiedAt, ClipContent.Files(files, files.sumOf { it.length() }))
            }
            else -> null
        }
    }

    /** Null when one is gone. Never anything outside the folder for them. */
    private fun filesIn(saved: String): List<File>? = try {
        val places = JSONArray(saved)
        List(places.length()) { File(received, places.getString(it)) }
            .takeIf { files -> files.isNotEmpty() && files.all { it.isFile && it.canonicalFile.startsWith(received.canonicalFile) } }
    } catch (_: JSONException) {
        null
    } catch (_: IOException) {
        null
    }

    fun text(id: Long): String? {
        val database = readableDatabase
        val keys = cipher(database)
        return database.rawQuery("SELECT text FROM clips WHERE id = ? AND kind = $TEXT", arrayOf(id.toString()))
            .use { if (it.moveToFirst()) savedText(it, 0, keys) else null }
    }

    fun preview(id: Long): ByteArray? = picture(id) { rows, keys -> keys.decrypt(rows.getBlob(1), "preview ${rows.getString(0)}") }

    fun picture(id: Long): ByteArray? = picture(id) { rows, keys ->
        val name = rows.getString(0)
        try {
            keys.decrypt(File(pictures, name).readBytes(), "picture $name")
        } catch (_: IOException) {
            null
        }
    }

    private fun picture(id: Long, read: (Cursor, HistoryCipher) -> ByteArray?): ByteArray? {
        val database = readableDatabase
        val keys = cipher(database) ?: return null
        return database.rawQuery("SELECT file, preview FROM pictures WHERE clip_id = ?", arrayOf(id.toString()))
            .use { if (it.moveToFirst()) read(it, keys) else null }
    }

    /** Never half of a character that takes two. */
    private fun previewOf(text: String): String {
        val start = text.take(PREVIEW_LENGTH)
        val whole = if (start.length < text.length && start.last().isHighSurrogate()) start.dropLast(1) else start
        return whole.trim()
    }

    fun removeUntil(cutoff: Long) {
        writableDatabase.execSQL("DELETE FROM clips WHERE copied_at <= ?", arrayOf(cutoff))
        removeLoosePictures()
    }

    private companion object {
        const val ENCRYPTED_VERSION = 2
        const val IMAGES_VERSION = 3
        const val FRIENDS_VERSION = 4
        const val MOST_CLIPS = 500
        const val MOST_PICTURE_BYTES = 1024L * 1024 * 1024
        const val FRIEND_SHARE = 4
        const val PREVIEW_LENGTH = 300
        // The kinds of copies, as they are saved.
        const val TEXT = 0
        const val IMAGE = 1
        const val FILES = 2
    }
}
