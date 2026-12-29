package io.github.thermedwolf.clippie.history

import java.security.SecureRandom

/** The keys of the history could not be made or opened. */
class HistoryKeyException(message: String, cause: Exception? = null) : Exception(message, cause)

/** Makes and opens the keys of the history, which are saved locked by [wrap]. */
class HistoryKeys(
    private val wrap: (ByteArray) -> ByteArray = KeyWrapper::wrap,
    private val unwrap: (ByteArray) -> ByteArray = KeyWrapper::unwrap,
) {
    class Made(val keys: ByteArray, val wrapped: ByteArray)

    /** Only keys that can be opened again, or what they encrypt would be lost. */
    fun make(): Made = guarded {
        val keys = ByteArray(HistoryCipher.KEY_LENGTH).also { SecureRandom().nextBytes(it) }
        val wrapped = wrap(keys)
        check(unwrap(wrapped).contentEquals(keys)) { "the keys changed" }
        Made(keys, wrapped)
    }

    fun open(wrapped: ByteArray): ByteArray = guarded { unwrap(wrapped) }

    // How the Keystore fails differs per phone, also in the kind of exception.
    private fun <T> guarded(work: () -> T): T = try {
        work()
    } catch (error: Exception) {
        throw HistoryKeyException("the Keystore does not work", error)
    }
}
