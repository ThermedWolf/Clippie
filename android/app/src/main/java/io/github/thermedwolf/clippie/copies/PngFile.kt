package io.github.thermedwolf.clippie.copies

import java.nio.ByteBuffer

/** A PNG of a size that may be decoded. Looks only at how the file is built, and decodes nothing. */
class PngFile private constructor(val bytes: ByteArray, val width: Int, val height: Int) {
    companion object {
        private val SIGNATURE = byteArrayOf(0x89.toByte(), 'P'.code.toByte(), 'N'.code.toByte(), 'G'.code.toByte(), 13, 10, 26, 10)
        /** Each part has its length and its name in front, and a checksum behind it. */
        private const val AROUND_PART = 12
        private const val HEADER_LENGTH = 13
        /** Compressed, and any number of them: a small file could fill the memory. */
        private val NOTES = setOf("tEXt", "zTXt", "iTXt")

        fun isPng(bytes: ByteArray) = bytes.size >= SIGNATURE.size && SIGNATURE.indices.all { bytes[it] == SIGNATURE[it] }

        /** Without its notes. Null when it is no whole PNG, or too large. */
        fun check(bytes: ByteArray): PngFile? {
            if (bytes.size > ClipImage.MAX_BYTES || !isPng(bytes))
                return null
            val parts = partsOf(bytes) ?: return null
            val header = parts.first()
            if (header.name != "IHDR" || header.length != AROUND_PART + HEADER_LENGTH)
                return null
            val size = ByteBuffer.wrap(bytes, header.start + 8, 8)
            val width = size.getInt()
            val height = size.getInt()
            if (!ClipImage.fits(width, height))
                return null
            return PngFile(join(bytes, parts.filter { it.name !in NOTES }), width, height)
        }

        private class Part(val name: String, val start: Int, val length: Int)

        /** Up to the end mark; what comes after it does not belong to the image. */
        private fun partsOf(bytes: ByteArray): List<Part>? {
            val parts = mutableListOf<Part>()
            var at = SIGNATURE.size
            while (bytes.size - at >= AROUND_PART) {
                val length = ByteBuffer.wrap(bytes, at, 4).getInt().toLong() and 0xffffffffL
                if (length + AROUND_PART > bytes.size - at)
                    return null
                val part = Part(String(bytes, at + 4, 4, Charsets.ISO_8859_1), at, length.toInt() + AROUND_PART)
                parts += part
                if (part.name == "IEND")
                    return parts
                at += part.length
            }
            return null
        }

        private fun join(bytes: ByteArray, parts: List<Part>): ByteArray {
            val size = SIGNATURE.size + parts.sumOf { it.length }
            if (size == bytes.size)
                return bytes
            val joined = bytes.copyOf(size)
            var at = SIGNATURE.size
            for (part in parts) {
                bytes.copyInto(joined, at, part.start, part.start + part.length)
                at += part.length
            }
            return joined
        }
    }
}
