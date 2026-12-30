package io.github.thermedwolf.clippie.sync

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class CborTest {
    private fun bytes(hex: String) = hex.chunked(2).map { it.toInt(16).toByte() }.toByteArray()

    @Test
    fun writesWhatTheStandardSays() {
        // {"type": "copy", "sequence": 1000, "late": false}, as in RFC 8949.
        val expected = bytes("a3" + "6474797065" + "64636f7079" + "6873657175656e6365" + "1903e8" + "646c617465" + "f4")
        assertArrayEquals(expected, Cbor.encode(linkedMapOf("type" to "copy", "sequence" to 1000L, "late" to false)))
    }

    @Test
    fun readsBackEveryKindOfValue() {
        val numbers = listOf(0L, 23, 24, 255, 256, 65535, 65536, 4294967295, 4294967296, Long.MAX_VALUE, -1, -500, Long.MIN_VALUE)
        for (number in numbers)
            assertEquals(mapOf("n" to number), Cbor.decode(Cbor.encode(mapOf("n" to number))))
        val texts = mapOf("a" to "", "b" to "é € 🎉\n", "c" to "x".repeat(70_000), "yes" to true, "no" to false)
        assertEquals(texts, Cbor.decode(Cbor.encode(texts)))
        val files = mapOf("files" to listOf(mapOf("name" to "a.txt", "size" to 5L), mapOf("name" to "b", "size" to 0L)), "none" to emptyList<Any>())
        assertEquals(files, Cbor.decode(Cbor.encode(files)))
        assertArrayEquals(byteArrayOf(1, -1), Cbor.decode(Cbor.encode(mapOf("b" to byteArrayOf(1, -1))))!!["b"] as ByteArray)
    }

    @Test
    fun refusesAnythingElse() {
        val wrong = mapOf(
            "nothing" to "", "not a map" to "6161", "cut off" to "a1616b", "more than one" to "a0a0",
            "a key that is no text" to "a10101", "text longer than the message" to "a1616b7a7fffffff61",
            "more entries than fit" to "bb7fffffffffffffff", "a negative size" to "a1616b5bffffffffffffffff",
            "endless" to "bfff", "an endless list" to "a1616b9f", "a list longer than the message" to "a1616b9a7fffffff",
            "lists in lists" to "a1616b" + "81".repeat(2000) + "80", "maps in maps" to "a1616b".repeat(1000) + "a0", "broken text" to "a1616b61ff", "a reserved size" to "a1616b1c",
        )
        for ((name, hex) in wrong)
            assertNull(name, Cbor.decode(bytes(hex)))
    }
}
