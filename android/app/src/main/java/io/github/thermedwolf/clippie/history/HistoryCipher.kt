package io.github.thermedwolf.clippie.history

import java.security.GeneralSecurityException
import javax.crypto.Cipher
import javax.crypto.Mac
import javax.crypto.spec.GCMParameterSpec
import javax.crypto.spec.SecretKeySpec

/** AES-256-GCM for the saved copies, with a second key to find a text again. */
class HistoryCipher(keys: ByteArray) {
    private val textKey = SecretKeySpec(keys, 0, HALF, "AES")
    private val hashKey = SecretKeySpec(keys, HALF, HALF, "HmacSHA256")

    /** The nonce, the encrypted text and the tag. */
    fun encrypt(text: String): ByteArray {
        val cipher = Cipher.getInstance(TRANSFORMATION).apply { init(Cipher.ENCRYPT_MODE, textKey) }
        return cipher.iv + cipher.doFinal(text.toByteArray())
    }

    /** Null when the key is another one or the data was changed. */
    fun decrypt(sealed: ByteArray): String? = try {
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, textKey, GCMParameterSpec(TAG_BITS, sealed, 0, NONCE_LENGTH))
        String(cipher.doFinal(sealed, NONCE_LENGTH, sealed.size - NONCE_LENGTH))
    } catch (_: GeneralSecurityException) {
        null
    } catch (_: IllegalArgumentException) {
        null
    }

    /** Keyed, so nobody without the key can test whether a guessed text is in the history. */
    fun hash(text: String): ByteArray = Mac.getInstance("HmacSHA256").apply { init(hashKey) }.doFinal(text.toByteArray())

    companion object {
        const val KEY_LENGTH = 64
        private const val HALF = KEY_LENGTH / 2
        private const val TRANSFORMATION = "AES/GCM/NoPadding"
        private const val NONCE_LENGTH = 12
        private const val TAG_BITS = 128
    }
}
