package io.github.thermedwolf.clippie.copies

import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.util.zip.CRC32
import java.util.zip.Deflater
import kotlin.random.Random

/** Makes PNG files for the tests. */
object Png {
    private val SIGNATURE = byteArrayOf(0x89.toByte(), 0x50, 0x4e, 0x47, 13, 10, 26, 10)

    fun part(name: String, data: ByteArray = ByteArray(0)): ByteArray {
        val body = name.toByteArray() + data
        val checksum = CRC32().apply { update(body) }.value.toInt()
        return ByteBuffer.allocate(body.size + 8).putInt(data.size).put(body).putInt(checksum).array()
    }

    fun header(width: Int, height: Int) =
        part("IHDR", ByteBuffer.allocate(13).putInt(width).putInt(height).put(byteArrayOf(8, 2, 0, 0, 0)).array())

    fun of(vararg parts: ByteArray) = parts.fold(SIGNATURE) { file, part -> file + part }

    /** Hardly compresses, so it is about 3 bytes per pixel. */
    fun noise(width: Int, height: Int, seed: Int): ByteArray {
        val random = Random(seed)
        val rows = ByteArrayOutputStream()
        repeat(height) {
            rows.write(0)
            rows.write(random.nextBytes(width * 3))
        }
        return of(header(width, height), part("IDAT", deflate(rows.toByteArray())), part("IEND"))
    }

    private fun deflate(data: ByteArray): ByteArray {
        val deflater = Deflater().apply { setInput(data); finish() }
        val out = ByteArrayOutputStream()
        val buffer = ByteArray(64 * 1024)
        while (!deflater.finished())
            out.write(buffer, 0, deflater.deflate(buffer))
        deflater.end()
        return out.toByteArray()
    }
}
