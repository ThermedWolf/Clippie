package io.github.thermedwolf.clippie.copies

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class PngFileTest {
    private val pixels = Png.part("IDAT", byteArrayOf(1, 2, 3))
    private val end = Png.part("IEND")

    @Test
    fun readsTheSizeAndKeepsTheRest() {
        val png = Png.noise(7, 5, seed = 1)
        val checked = PngFile.check(png)!!
        assertEquals(7 to 5, checked.width to checked.height)
        assertArrayEquals(png, checked.bytes)
    }

    @Test
    fun takesOutNotesAndWhatComesAfterTheEnd() {
        val header = Png.header(2, 2)
        val plain = Png.of(header, pixels, end)
        val noted = Png.of(header, Png.part("zTXt", ByteArray(500)), pixels, Png.part("tEXt"), Png.part("iTXt"), end) + ByteArray(9)
        assertArrayEquals(plain, PngFile.check(noted)!!.bytes)
    }

    @Test
    fun refusesWhatIsNoPngOfAGoodSize() {
        val wrong = mapOf(
            "nothing" to ByteArray(0),
            "a JPEG" to byteArrayOf(0xff.toByte(), 0xd8.toByte(), 0xff.toByte()) + ByteArray(50),
            "no header" to Png.of(pixels, end),
            "no end" to Png.of(Png.header(2, 2), pixels),
            "cut off" to Png.noise(9, 9, seed = 2).dropLast(5).toByteArray(),
            "a header of another length" to Png.of(Png.part("IHDR", ByteArray(4)), pixels, end),
            "a part longer than the file" to Png.of(Png.header(2, 2)) + byteArrayOf(-1, -1, -1, -1) + "IDAT".toByteArray() + ByteArray(20),
            "no width" to Png.of(Png.header(0, 5), pixels, end),
            "a negative height" to Png.of(Png.header(5, -5), pixels, end),
            "too many pixels" to Png.of(Png.header(50_001, 1000), pixels, end),
            "too many bytes" to Png.of(Png.header(2, 2), Png.part("IDAT", ByteArray(ClipImage.MAX_BYTES)), end),
        )
        for ((name, bytes) in wrong)
            assertNull(name, PngFile.check(bytes))
    }
}
