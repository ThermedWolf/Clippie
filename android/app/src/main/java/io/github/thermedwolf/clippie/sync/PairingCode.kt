package io.github.thermedwolf.clippie.sync

import java.nio.ByteBuffer
import java.security.MessageDigest
import java.security.SecureRandom

/**
 * The code both screens show. Each side adds a number of its own, and the asking
 * side first commits to its number, so nobody in between can steer the code.
 */
object PairingCode {
    const val NUMBER_SIZE = 32
    private const val CODES = 1_000_000UL

    class Side(val id: String, val number: ByteArray)

    fun randomNumber() = ByteArray(NUMBER_SIZE).also(SecureRandom()::nextBytes)

    fun commitment(number: ByteArray): ByteArray = sha256("clippie commitment:".toByteArray(), number)

    fun codeFor(asking: Side, asked: Side): String {
        // The ids and numbers have a fixed length, so they cannot run into each other.
        val hash = sha256(asking.id.toByteArray(), asking.number, asked.id.toByteArray(), asked.number)
        val digits = (ByteBuffer.wrap(hash).getLong().toULong() % CODES).toString().padStart(6, '0')
        return "${digits.take(3)} ${digits.drop(3)}"
    }

    private fun sha256(vararg parts: ByteArray): ByteArray =
        MessageDigest.getInstance("SHA-256").apply { parts.forEach(::update) }.digest()
}
