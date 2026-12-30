package io.github.thermedwolf.clippie.copies

import android.graphics.Bitmap
import android.graphics.ImageDecoder
import java.io.ByteArrayOutputStream
import java.io.IOException
import java.nio.ByteBuffer
import kotlin.math.max
import kotlin.math.min

/**
 * Decodes copied images. Takes a while, so not on the main thread. Only a PNG, which is what
 * devices send each other, and a JPEG, which is what a camera makes: each other format would
 * be one more decoder that a hostile app can attack.
 */
object ImageReader {
    /** Sharp on a card, and small enough for one row of the database. */
    private const val PREVIEW_WIDTH = 720
    private const val PREVIEW_HEIGHT = 360
    /** Larger photos are made smaller: as a PNG they would be too large to share. */
    private const val MOST_PHOTO_PIXELS = 12_600_000L

    /** Null when it is no PNG, damaged or too large. */
    fun check(bytes: ByteArray): ClipImage? = guarded {
        PngFile.check(bytes)?.let { ClipImage(it.bytes, previewOf(it), it.width, it.height) }
    }

    /** Also takes a photo, and makes a PNG of it, without its notes such as the place it was taken. */
    fun read(bytes: ByteArray): ClipImage? =
        if (isJpeg(bytes)) guarded { pngOf(bytes) }?.let(::check) else check(bytes)

    private fun isJpeg(bytes: ByteArray) =
        bytes.size > 3 && bytes[0] == 0xff.toByte() && bytes[1] == 0xd8.toByte() && bytes[2] == 0xff.toByte()

    private fun <T> guarded(work: () -> T?): T? = try {
        work()
    } catch (_: IOException) {
        null // Damaged.
    } catch (_: RuntimeException) {
        null // The same, as some versions of Android report it.
    } catch (_: OutOfMemoryError) {
        null // Too large for this phone.
    }

    private fun previewOf(png: PngFile): ByteArray {
        val scale = min(1f, min(PREVIEW_WIDTH / png.width.toFloat(), PREVIEW_HEIGHT / png.height.toFloat()))
        val small = decode(png.bytes, "image/png") { decoder, _, _ ->
            // A line of one pixel high stays one pixel high.
            decoder.setTargetSize(max(1, (png.width * scale).toInt()), max(1, (png.height * scale).toInt()))
        }
        return compress(small)
    }

    private fun pngOf(jpeg: ByteArray): ByteArray? {
        var smaller = 0
        while (smaller < 3) {
            val png = compress(
                decode(jpeg, "image/jpeg") { decoder, width, height ->
                    var sample = 1 shl smaller
                    while (width.toLong() * height / (sample * sample) > MOST_PHOTO_PIXELS)
                        sample *= 2
                    decoder.setTargetSampleSize(sample)
                },
            )
            if (png.size <= ClipImage.MAX_BYTES)
                return png
            smaller++
        }
        return null
    }

    private fun decode(bytes: ByteArray, type: String, prepare: (ImageDecoder, Int, Int) -> Unit): Bitmap =
        ImageDecoder.decodeBitmap(ImageDecoder.createSource(ByteBuffer.wrap(bytes))) { decoder, info, _ ->
            check(info.mimeType == type && ClipImage.fits(info.size.width, info.size.height)) { "another image than expected" }
            decoder.allocator = ImageDecoder.ALLOCATOR_SOFTWARE // The others cannot be compressed again.
            prepare(decoder, info.size.width, info.size.height)
        }

    private fun compress(bitmap: Bitmap): ByteArray = ByteArrayOutputStream().use {
        bitmap.compress(Bitmap.CompressFormat.PNG, 100, it)
        bitmap.recycle()
        it.toByteArray()
    }
}
