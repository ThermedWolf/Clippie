package io.github.thermedwolf.clippie

import android.security.keystore.KeyGenParameterSpec
import android.security.keystore.KeyProperties
import android.util.Log
import io.github.thermedwolf.clippie.sync.DeviceIdentity
import java.math.BigInteger
import java.security.KeyPairGenerator
import java.security.KeyStore
import java.security.PrivateKey
import java.security.cert.X509Certificate
import java.security.spec.ECGenParameterSpec
import java.util.Date
import java.util.concurrent.TimeUnit
import javax.security.auth.x500.X500Principal

/** Keeps the key of this phone in Android's keystore, which never gives it away: not even to Clippie. */
object AndroidIdentity {
    private const val KEYSTORE = "AndroidKeyStore"
    private const val ALIAS = "clippie-device"
    private const val VALID_DAYS = 100 * 365L
    private const val CLOCK_SLACK_DAYS = 1L

    /** Null when the keystore does not work, which differs per phone in how it fails. Copies on the phone itself still work then. */
    fun loadOrCreate(): DeviceIdentity? = try {
        load()
    } catch (error: Exception) {
        Log.w("Clippie", "The key of this phone could not be used", error)
        null
    }

    private fun load(): DeviceIdentity {
        val store = KeyStore.getInstance(KEYSTORE).apply { load(null) }
        if (!store.containsAlias(ALIAS))
            create()
        return DeviceIdentity(store.getKey(ALIAS, null) as PrivateKey, store.getCertificate(ALIAS) as X509Certificate)
    }

    private fun create() {
        val now = System.currentTimeMillis()
        val key = KeyGenParameterSpec.Builder(ALIAS, KeyProperties.PURPOSE_SIGN)
            .setAlgorithmParameterSpec(ECGenParameterSpec("secp256r1"))
            // TLS hashes the text itself and asks for a signature of the result.
            .setDigests(KeyProperties.DIGEST_NONE, KeyProperties.DIGEST_SHA256)
            .setCertificateSubject(X500Principal("CN=Clippie"))
            .setCertificateSerialNumber(BigInteger.ONE)
            .setCertificateNotBefore(Date(now - TimeUnit.DAYS.toMillis(CLOCK_SLACK_DAYS)))
            .setCertificateNotAfter(Date(now + TimeUnit.DAYS.toMillis(VALID_DAYS)))
            .build()
        KeyPairGenerator.getInstance(KeyProperties.KEY_ALGORITHM_EC, KEYSTORE).apply { initialize(key) }.generateKeyPair()
    }
}
