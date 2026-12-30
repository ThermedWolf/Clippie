package io.github.thermedwolf.clippie.copies

/**
 * A copied image that was checked: a PNG that can be decoded, with a small version of it
 * for the screen. The same limits as in the desktop's clip_image.h, which explains them.
 */
class ClipImage(val png: ByteArray, val preview: ByteArray, val width: Int, val height: Int) {
    companion object {
        const val MAX_BYTES = 25 * 1024 * 1024
        /** A small file can hold an image that takes gigabytes once it is decoded. */
        const val MAX_PIXELS = 50_000_000L

        fun fits(width: Int, height: Int) = width > 0 && height > 0 && width.toLong() * height <= MAX_PIXELS
    }
}
