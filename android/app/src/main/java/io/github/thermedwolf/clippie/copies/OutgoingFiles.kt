package io.github.thermedwolf.clippie.copies

import java.io.File
import java.io.IOException
import java.io.RandomAccessFile

/**
 * Files on their way to other devices. Android lets Clippie read the files of another app
 * only for a moment, so those are copies of its own, in [folder]. That is gone once every
 * device is done with it. Without one, the files belong to the history and stay.
 */
class OutgoingFiles(private val folder: File?, private val files: List<File>) {
    private var users = 0
    private val sizes = files.map { it.length() }
    val size = sizes.sum()
    val announced get() = files.mapIndexed { index, file -> AnnouncedFile(file.name, sizes[index]) }

    @Synchronized
    fun keep() {
        users++
    }

    @Synchronized
    fun release() {
        if (--users == 0)
            folder?.deleteRecursively()
    }

    /** When they are not sent at all. */
    fun discard() {
        keep()
        release()
    }

    /** The bytes from [start] of all files in a row. Null when they cannot be read. */
    fun read(start: Long, most: Int): ByteArray? = try {
        val data = ByteArray(minOf(most.toLong(), size - start).toInt())
        var filled = 0
        var fileStart = 0L
        for ((index, file) in files.withIndex()) {
            val from = start + filled - fileStart
            val length = minOf(sizes[index] - from, (data.size - filled).toLong()).toInt()
            if (from >= 0 && length > 0) {
                RandomAccessFile(file, "r").use {
                    it.seek(from)
                    it.readFully(data, filled, length)
                }
                filled += length
            }
            fileStart += sizes[index]
        }
        data
    } catch (_: IOException) {
        null
    }
}
