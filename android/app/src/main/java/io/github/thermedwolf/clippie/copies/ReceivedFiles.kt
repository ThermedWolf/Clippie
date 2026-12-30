package io.github.thermedwolf.clippie.copies

import android.annotation.SuppressLint
import java.io.File
import java.io.FileOutputStream
import java.io.IOException
import java.io.OutputStream
import java.util.UUID

/** A file as the sending device describes it. */
class AnnouncedFile(val name: String, val size: Long)

/**
 * Files from other devices. Other apps have to be able to open them, so they are not
 * encrypted: they are in a folder only Clippie can read, and do not stay long.
 */
class ReceivedFiles(private val folder: File, private val limits: Limits = Limits()) {
    /** Tests use other limits. */
    class Limits(
        val keptMs: Long = 24 * 60 * 60 * 1000L,
        /** Of all of them together. The oldest make room. */
        val totalBytes: Long = 1024L * 1024 * 1024,
        /** Stays free for everything else on the phone. */
        val spareBytes: Long = SPARE_BYTES,
    )

    init {
        // Left behind when Clippie ended while they arrived.
        folder.listFiles { file -> file.name.startsWith(ARRIVING) }?.forEach { it.deleteRecursively() }
        removeOld()
    }

    /** Null when there are too many, or no room. */
    @Synchronized
    fun begin(files: List<AnnouncedFile>, fromFriend: Boolean = false): Arriving? {
        val sizes = files.map { it.size }
        // Each one first, so that the sum cannot overflow.
        if (files.isEmpty() || files.size > MOST_FILES || sizes.any { it !in 0..MAX_BYTES } || sizes.sum() > MAX_BYTES)
            return null
        makeRoom(sizes.sum(), fromFriend)
        val place = File(folder, ARRIVING + UUID.randomUUID())
        if (!place.mkdirs())
            return null
        if (!hasRoom(place, sizes.sum(), limits.spareBytes)) {
            place.deleteRecursively()
            return null
        }
        return Arriving(place, SafeName.allOf(files.map { it.name }), sizes, fromFriend)
    }

    /** What arrived until then. */
    @Synchronized
    fun removeUntil(moment: Long) = folders().filter { arrivalOf(it) <= moment }.forEach { it.deleteRecursively() }

    fun removeOld() = removeUntil(System.currentTimeMillis() - limits.keptMs)

    /** When the oldest has to go; null without any. At most the usual time, also when the clock was wrong. */
    @Synchronized
    fun nextRemoval(): Long? {
        val latest = System.currentTimeMillis() + limits.keptMs
        return folders().firstOrNull()?.let { minOf(arrivalOf(it) + limits.keptMs, latest) }
    }

    /** Oldest first. */
    private fun folders() = folder.listFiles { file -> arrivalOf(file) > 0 }.orEmpty().sortedBy(::arrivalOf)

    /** The name of a folder starts with when its files arrived. */
    private fun arrivalOf(place: File) = place.name.substringBefore('-').toLongOrNull() ?: 0

    private fun makeRoom(size: Long, forFriend: Boolean) {
        val limit = if (forFriend) limits.totalBytes / FRIEND_SHARE else limits.totalBytes
        val sizes = folders().filter { (OF_FRIEND in it.name) == forFriend }
            .associateWith { place -> place.walk().filter { it.isFile }.sumOf { it.length() } }
        var total = size + sizes.values.sum()
        for ((place, freed) in sizes) {
            if (total <= limit)
                return
            place.deleteRecursively()
            total -= freed
        }
    }

    /** Files that are still arriving, in a folder of their own. They only stay once [finish] worked. */
    inner class Arriving internal constructor(
        private val place: File, private val names: List<String>, private val sizes: List<Long>, private val fromFriend: Boolean,
    ) {
        private var index = 0
        private var left = 0L
        private var output: OutputStream? = null

        /** The next bytes of all files in a row. False when they cannot be saved, or are more than was announced. */
        fun write(data: ByteArray): Boolean = try {
            var at = 0
            while (at < data.size) {
                while (left == 0L)
                    if (!startNext())
                        return false
                val length = minOf(left, (data.size - at).toLong()).toInt()
                output!!.write(data, at, length)
                left -= length
                at += length
            }
            true
        } catch (_: IOException) {
            false
        }

        /** Null when not every byte is there. */
        fun finish(): List<File>? = try {
            // Only empty ones can still be missing.
            while (left == 0L && index < sizes.size && sizes[index] == 0L)
                startNext()
            output?.close()
            val finished = File(folder, "${System.currentTimeMillis()}${if (fromFriend) OF_FRIEND else "-"}${UUID.randomUUID()}")
            val isWhole = left == 0L && index == sizes.size
            if (isWhole && place.renameTo(finished)) names.map { File(finished, it) } else null
        } catch (_: IOException) {
            null
        }

        fun discard() {
            try {
                output?.close()
            } catch (_: IOException) {
                // What it still wanted to write is not needed.
            }
            place.deleteRecursively()
        }

        private fun startNext(): Boolean {
            if (index == sizes.size)
                return false
            output?.close()
            val file = File(place, names[index])
            if (!file.createNewFile()) // Never over something that is there.
                throw IOException("a file is in the way")
            output = FileOutputStream(file)
            left = sizes[index++]
            return true
        }
    }

    companion object {
        /** Of one copy, as on the desktop. */
        const val MAX_BYTES = 100L * 1024 * 1024
        const val MOST_FILES = 500
        const val SPARE_BYTES = 512L * 1024 * 1024
        /** Files of friends get this part of the total, on top of it. So they never push out others. */
        private const val FRIEND_SHARE = 4
        private const val ARRIVING = "arriving-"
        /** After the moment, for files that a friend sent. */
        private const val OF_FRIEND = "-friend-"

        /** Android could free more by emptying what other apps keep for speed, which a copy is not worth. */
        @SuppressLint("UsableSpace")
        fun hasRoom(folder: File, size: Long, spare: Long = SPARE_BYTES) = folder.usableSpace >= size + spare
    }
}
