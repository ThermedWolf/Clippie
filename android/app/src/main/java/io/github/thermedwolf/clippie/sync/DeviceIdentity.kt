package io.github.thermedwolf.clippie.sync

import java.net.Socket
import java.security.MessageDigest
import java.security.Principal
import java.security.PrivateKey
import java.security.cert.Certificate
import java.security.cert.X509Certificate
import javax.net.ssl.SSLContext
import javax.net.ssl.SSLEngine
import javax.net.ssl.X509ExtendedKeyManager
import javax.net.ssl.X509ExtendedTrustManager

/** The key and certificate that make this device recognizable to the others. */
class DeviceIdentity(private val key: PrivateKey, private val certificate: X509Certificate) {
    val id = idOf(certificate)

    /** A new one for each connection: a resumed session would skip showing the certificate. */
    fun newTlsContext(): SSLContext = SSLContext.getInstance("TLSv1.3").apply {
        init(arrayOf(OwnKey(key, certificate)), arrayOf(AnyCertificate), null)
    }

    companion object {
        private val ID = Regex("[0-9a-f]{64}")

        fun isId(text: String) = ID.matches(text)

        fun idOf(certificate: Certificate): String =
            MessageDigest.getInstance("SHA-256").digest(certificate.encoded).joinToString("") { "%02x".format(it) }
    }
}

private class OwnKey(private val key: PrivateKey, private val certificate: X509Certificate) : X509ExtendedKeyManager() {
    override fun getClientAliases(keyType: String?, issuers: Array<out Principal>?) = arrayOf(ALIAS)
    override fun getServerAliases(keyType: String?, issuers: Array<out Principal>?) = arrayOf(ALIAS)
    override fun chooseClientAlias(keyTypes: Array<out String>?, issuers: Array<out Principal>?, socket: Socket?) =
        ALIAS.takeIf { keyTypes.orEmpty().any(::isOurs) }
    override fun chooseServerAlias(keyType: String?, issuers: Array<out Principal>?, socket: Socket?) =
        ALIAS.takeIf { keyType != null && isOurs(keyType) }
    override fun chooseEngineClientAlias(keyTypes: Array<out String>?, issuers: Array<out Principal>?, engine: SSLEngine?) =
        chooseClientAlias(keyTypes, issuers, null)
    override fun chooseEngineServerAlias(keyType: String?, issuers: Array<out Principal>?, engine: SSLEngine?) =
        chooseServerAlias(keyType, issuers, null)
    override fun getCertificateChain(alias: String?) = arrayOf(certificate)
    override fun getPrivateKey(alias: String?) = key

    // Named "EC" or "EC_EC", depending on who asks.
    private fun isOurs(keyType: String) = keyType.startsWith("EC")

    private companion object {
        const val ALIAS = "clippie"
    }
}

/**
 * Nobody signs these certificates. [DeviceSync] compares the fingerprint instead,
 * and the handshake still proves that the other side has the matching key.
 */
@Suppress("CustomX509TrustManager", "TrustAllX509TrustManager")
private object AnyCertificate : X509ExtendedTrustManager() {
    override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?) = Unit
    override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?) = Unit
    override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?, socket: Socket?) = Unit
    override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?, socket: Socket?) = Unit
    override fun checkClientTrusted(chain: Array<out X509Certificate>?, authType: String?, engine: SSLEngine?) = Unit
    override fun checkServerTrusted(chain: Array<out X509Certificate>?, authType: String?, engine: SSLEngine?) = Unit
    override fun getAcceptedIssuers() = emptyArray<X509Certificate>()
}
