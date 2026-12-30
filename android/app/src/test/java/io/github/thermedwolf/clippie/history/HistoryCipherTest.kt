package io.github.thermedwolf.clippie.history

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Test

class HistoryCipherTest {
    private val cipher = HistoryCipher(ByteArray(HistoryCipher.KEY_LENGTH) { it.toByte() })

    @Test
    fun decryptsWhatItEncrypted() {
        val sealed = cipher.encrypt("secret words 😀")
        assertEquals("secret words 😀", cipher.decrypt(sealed))
        assertFalse(String(sealed).contains("secret"))
    }

    @Test
    fun refusesChangedDataAndOtherKeys() {
        val sealed = cipher.encrypt("text")
        assertNull(HistoryCipher(ByteArray(HistoryCipher.KEY_LENGTH)).decrypt(sealed))
        sealed[sealed.lastIndex] = (sealed.last().toInt() xor 1).toByte()
        assertNull(cipher.decrypt(sealed))
        assertNull(cipher.decrypt(ByteArray(3)))
    }

    @Test
    fun opensAnImageOnlyWithItsOwnLabel() {
        val sealed = cipher.encrypt(byteArrayOf(1, 2, 3), "picture a")
        assertArrayEquals(byteArrayOf(1, 2, 3), cipher.decrypt(sealed, "picture a"))
        assertNull(cipher.decrypt(sealed, "picture b"))
        assertNull(cipher.decrypt(sealed))
    }

    @Test
    fun hashesTheSameTextTheSame() {
        assertArrayEquals(cipher.hash("text"), cipher.hash("text"))
    }
}
