package io.github.thermedwolf.clippie.history

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import java.security.KeyStore
import javax.crypto.Cipher
import javax.crypto.KeyGenerator
import javax.crypto.SecretKey
import javax.crypto.spec.GCMParameterSpec

/**
 * Locks the keys of the history with a key that never leaves the Android Keystore. Asking
 * the Keystore for every copy would be slow, so it only opens those keys, once.
 */
object KeyWrapper {
    private const val STORE = "AndroidKeyStore"
    private const val ALIAS = "history"
    private const val TRANSFORMATION = "AES/GCM/NoPadding"
    private const val NONCE_LENGTH = 12

    fun wrap(keys: ByteArray): ByteArray {
        val cipher = Cipher.getInstance(TRANSFORMATION).apply { init(Cipher.ENCRYPT_MODE, existingKey() ?: newKey()) }
        return cipher.iv + cipher.doFinal(keys)
    }

    fun unwrap(wrapped: ByteArray): ByteArray {
        val key = checkNotNull(existingKey()) { "the key of the history is gone" }
        val cipher = Cipher.getInstance(TRANSFORMATION)
        cipher.init(Cipher.DECRYPT_MODE, key, GCMParameterSpec(128, wrapped, 0, NONCE_LENGTH))
        return cipher.doFinal(wrapped, NONCE_LENGTH, wrapped.size - NONCE_LENGTH)
    }

    private fun existingKey(): SecretKey? =
        KeyStore.getInstance(STORE).apply { load(null) }.getKey(ALIAS, null) as SecretKey?

    private fun newKey(): SecretKey {
        val spec = KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_ENCRYPT or KeyProperties.PURPOSE_DECRYPT)
            .setBlockModes(KeyProperties.BLOCK_MODE_GCM)
            .setEncryptionPaddings(KeyProperties.ENCRYPTION_PADDING_NONE)
            .setKeySize(256)
            .build()
        return KeyGenerator.getInstance(KeyProperties.KEY_ALGORITHM_AES, STORE).apply { init(spec) }.generateKey()
    }
}
