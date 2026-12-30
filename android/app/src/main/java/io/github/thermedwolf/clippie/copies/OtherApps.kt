package io.github.thermedwolf.clippie.copies

import android.content.ContentResolver
import android.content.Context
import android.net.Uri
import android.os.CancellationSignal
import android.provider.OpenableColumns
import java.io.Closeable
import java.io.File
import java.io.IOException
import java.io.InputStream
import java.util.UUID
import kotlin.coroutines.resume
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.asExecutor
import kotlinx.coroutines.suspendCancellableCoroutine
import kotlinx.coroutines.withTimeoutOrNull

/**
 * Reads images and files that another app copied or shared. That app answers each call
 * itself, so it may be slow, send without an end, or lie about what it has.
 */
class OtherApps(private val context: Context) {
    private val resolver = context.contentResolver
    private val outgoing = File(context.cacheDir, "outgoing")

    init {
        outgoing.deleteRecursively() // Left behind when Clippie ended while it was sending.
    }

    /** Whether it is something of another app. Any app can ask Clippie to read its own files. */
    fun isForeign(uri: Uri): Boolean =
        uri.scheme == ContentResolver.SCHEME_CONTENT && uri.authority?.substringAfterLast('@') != CopyProvider.authority(context)

    /** By what the app says it is; what is really in it is checked later. */
    suspend fun isImage(uri: Uri): Boolean = reading { resolver.getType(uri) in IMAGE_TYPES } ?: false

    /** Null when it is too large or cannot be read. */
    suspend fun bytes(uri: Uri): ByteArray? = reading { call ->
        call.open(uri)?.use { input ->
            val limit = ClipImage.MAX_BYTES
            val data = input.readNBytesUpTo(limit + 1)
            data.takeIf { it.size <= limit }
        }
    }

    /** Copies of them to send. Null when they are too large or too many, or one cannot be read. */
    suspend fun files(uris: List<Uri>): OutgoingFiles? {
        if (uris.size > ReceivedFiles.MOST_FILES)
            return null
        return reading { call ->
            val folder = File(outgoing, UUID.randomUUID().toString())
            var isDone = false
            try {
                if (!folder.mkdirs() || !ReceivedFiles.hasRoom(folder, ReceivedFiles.MAX_BYTES))
                    return@reading null
                val files = SafeName.allOf(uris.map { nameOf(it, call) }).map { File(folder, it) }
                var left = ReceivedFiles.MAX_BYTES
                for ((uri, file) in uris.zip(files))
                    left -= call.open(uri)?.use { copy(it, file, left, call) } ?: return@reading null
                isDone = !call.isOver
                OutgoingFiles(folder, files).takeIf { isDone }
            } finally {
                if (!isDone)
                    folder.deleteRecursively()
            }
        }
    }

    private fun copy(input: InputStream, file: File, most: Long, call: Call): Long = file.outputStream().use { output ->
        val buffer = ByteArray(64 * 1024)
        var copied = 0L
        while (true) {
            val length = input.read(buffer)
            if (length < 0)
                return copied
            copied += length
            if (copied > most || call.isOver)
                throw IOException("too large, or stopped")
            output.write(buffer, 0, length)
        }
        copied
    }

    private fun InputStream.readNBytesUpTo(most: Int): ByteArray {
        val chunks = mutableListOf<ByteArray>()
        var size = 0
        val buffer = ByteArray(64 * 1024)
        while (size < most) {
            val length = read(buffer, 0, minOf(buffer.size, most - size))
            if (length < 0)
                break
            chunks += buffer.copyOf(length)
            size += length
        }
        val data = ByteArray(size)
        var at = 0
        for (chunk in chunks) {
            chunk.copyInto(data, at)
            at += chunk.size
        }
        return data
    }

    private fun nameOf(uri: Uri, call: Call): String {
        val name = resolver.query(uri, arrayOf(OpenableColumns.DISPLAY_NAME), null, null, null, call.signal)?.use {
            if (it.moveToFirst() && it.columnCount > 0) it.getString(0) else null
        }
        return name ?: uri.lastPathSegment.orEmpty()
    }

    /** One visit to another app, which can be ended from outside while that app does not answer. */
    private inner class Call {
        val signal = CancellationSignal()
        @Volatile private var input: Closeable? = null
        val isOver get() = signal.isCanceled

        fun open(uri: Uri): InputStream? =
            resolver.openAssetFileDescriptor(uri, "r", signal)?.createInputStream()?.also { input = it }

        fun end() {
            signal.cancel()
            try {
                input?.close()
            } catch (_: IOException) {
                // It is not needed any more.
            }
        }
    }

    /** Null when it fails or takes too long, and also when the caller no longer waits for it. */
    private suspend fun <T : Any> reading(work: (Call) -> T?): T? = withTimeoutOrNull(LIMIT_MS) {
        suspendCancellableCoroutine { waiting ->
            val call = Call()
            waiting.invokeOnCancellation { call.end() }
            Dispatchers.IO.asExecutor().execute {
                waiting.resume(
                    try {
                        work(call)
                    } catch (_: IOException) {
                        null
                    } catch (_: RuntimeException) {
                        null // Whatever goes wrong in the other app arrives here as one of these.
                    } catch (_: OutOfMemoryError) {
                        null
                    },
                )
            }
        }
    }

    private companion object {
        val IMAGE_TYPES = setOf("image/png", "image/jpeg", "image/jpg")
        /** A file may still have to come from the internet. */
        const val LIMIT_MS = 120_000L
    }
}
