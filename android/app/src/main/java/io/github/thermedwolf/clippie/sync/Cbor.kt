package io.github.thermedwolf.clippie.sync

import java.io.ByteArrayOutputStream
import java.nio.ByteBuffer
import java.nio.charset.CharacterCodingException

typealias Message = Map<String, Any>

/**
 * The part of CBOR (RFC 8949) that the messages between devices use: a map with text keys,
 * holding text, bytes, whole numbers, booleans, and lists of files, which are maps as well.
 */
object Cbor {
    private const val UNSIGNED = 0
    private const val NEGATIVE = 1
    private const val BYTES = 2
    private const val TEXT = 3
    private const val LIST = 4
    private const val MAP = 5
    private const val SIMPLE = 7
    private const val FALSE = 20
    private const val TRUE = 21
    /** A stranger could nest them until the memory runs out. The list of files needs three. */
    private const val DEEPEST = 4

    fun encode(message: Message): ByteArray {
        val out = ByteArrayOutputStream()
        out.writeValue(message)
        return out.toByteArray()
    }

    /** Null when it is anything else, so a stranger's message is refused as a whole. */
    fun decode(bytes: ByteArray): Message? {
        val input = ByteBuffer.wrap(bytes)
        return try {
            readMap(input, 1).takeUnless { input.hasRemaining() }
        } catch (_: CborException) {
            null
        }
    }

    private class CborException : Exception()

    private fun ByteArrayOutputStream.writeValue(value: Any) {
        when (value) {
            is String -> value.toByteArray().let { writeHead(TEXT, it.size.toLong()); write(it, 0, it.size) }
            is ByteArray -> { writeHead(BYTES, value.size.toLong()); write(value, 0, value.size) }
            is Boolean -> writeHead(SIMPLE, (if (value) TRUE else FALSE).toLong())
            is Long -> if (value >= 0) writeHead(UNSIGNED, value) else writeHead(NEGATIVE, value.inv())
            is Int -> writeValue(value.toLong())
            is List<*> -> { writeHead(LIST, value.size.toLong()); value.forEach { writeValue(it!!) } }
            is Map<*, *> -> {
                writeHead(MAP, value.size.toLong())
                value.forEach { (key, item) -> writeValue(key!!); writeValue(item!!) }
            }
            else -> throw IllegalArgumentException("Cannot send a ${value::class}")
        }
    }

    private fun ByteArrayOutputStream.writeHead(type: Int, argument: Long) {
        val (info, size) = when {
            argument < 24 -> argument.toInt() to 0
            argument < 1L shl 8 -> 24 to 1
            argument < 1L shl 16 -> 25 to 2
            argument < 1L shl 32 -> 26 to 4
            else -> 27 to 8
        }
        write((type shl 5) or info)
        for (index in size - 1 downTo 0)
            write((argument ushr (index * 8)).toInt() and 0xff)
    }

    private class Head(val type: Int, val argument: Long)

    private fun readHead(input: ByteBuffer): Head {
        val first = readNumber(input, 1).toInt()
        val info = first and 0x1f
        val argument = when (info) {
            in 0..23 -> info.toLong()
            in 24..27 -> readNumber(input, 1 shl (info - 24))
            else -> throw CborException()
        }
        // Numbers beyond a Long are never sent.
        if (argument < 0)
            throw CborException()
        return Head(first ushr 5, argument)
    }

    private fun readNumber(input: ByteBuffer, size: Int): Long {
        if (input.remaining() < size)
            throw CborException()
        return (0 until size).fold(0L) { number, _ -> (number shl 8) or (input.get().toLong() and 0xff) }
    }

    private fun readMap(input: ByteBuffer, depth: Int): Message {
        val head = readHead(input)
        if (head.type != MAP)
            throw CborException()
        return readEntries(input, head.argument, depth)
    }

    private fun readEntries(input: ByteBuffer, count: Long, depth: Int): Message {
        // Every entry takes at least two bytes, so this cannot promise more than there is.
        if (depth > DEEPEST || count > input.remaining() / 2)
            throw CborException()
        return buildMap {
            repeat(count.toInt()) {
                val key = readValue(input, depth) as? String ?: throw CborException()
                put(key, readValue(input, depth))
            }
        }
    }

    private fun readList(input: ByteBuffer, count: Long, depth: Int): List<Any> {
        if (depth > DEEPEST || count > input.remaining())
            throw CborException()
        return List(count.toInt()) { readValue(input, depth) }
    }

    /** [depth] is that of the map or list it is in. */
    private fun readValue(input: ByteBuffer, depth: Int): Any {
        val head = readHead(input)
        return when (head.type) {
            UNSIGNED -> head.argument
            NEGATIVE -> head.argument.inv()
            BYTES -> readBytes(input, head.argument)
            TEXT -> readText(input, head.argument)
            LIST -> readList(input, head.argument, depth + 1)
            MAP -> readEntries(input, head.argument, depth + 1)
            SIMPLE if head.argument == TRUE.toLong() -> true
            SIMPLE if head.argument == FALSE.toLong() -> false
            else -> throw CborException()
        }
    }

    private fun readBytes(input: ByteBuffer, size: Long): ByteArray {
        if (size > input.remaining())
            throw CborException()
        return ByteArray(size.toInt()).also(input::get)
    }

    private fun readText(input: ByteBuffer, size: Long): String = try {
        Charsets.UTF_8.newDecoder().decode(ByteBuffer.wrap(readBytes(input, size))).toString()
    } catch (_: CharacterCodingException) {
        throw CborException()
    }
}
