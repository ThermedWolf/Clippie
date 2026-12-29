package io.github.thermedwolf.clippie.sync

import java.io.DataInputStream
import java.io.DataOutputStream
import java.io.IOException
import java.net.InetAddress
import java.net.InetSocketAddress
import java.net.Socket
import java.security.GeneralSecurityException
import java.security.ProviderException
import java.util.concurrent.LinkedBlockingQueue
import javax.net.ssl.SSLSocket
import kotlin.concurrent.thread

/**
 * One encrypted connection to another Clippie. Both sides prove who they are;
 * whether that device is trusted is up to the listener, which is called on the loop.
 */
class PeerConnection private constructor(
    private val identity: DeviceIdentity,
    private val loop: SyncLoop,
    private val listener: Listener,
    private val socket: Socket,
    val address: InetAddress,
    /** Of the other side. */
    val port: Int,
    val isOutgoing: Boolean,
) {
    interface Listener {
        fun secured(connection: PeerConnection)
        fun received(connection: PeerConnection, message: Message)
        /** Comes once, also when the connection never worked. */
        fun closed(connection: PeerConnection)
    }

    /** Proven by the other side; empty until secured. */
    var peerId = ""
        private set
    /** What the other side says it is; for its picture only. */
    var kind = DeviceKind.UNKNOWN
    /** Since it was secured, and before that since it started. */
    val age get() = (System.nanoTime() - since) / 1_000_000

    private var since = System.nanoTime()
    private var isClosed = false
    private val outgoing = LinkedBlockingQueue<ByteArray>()
    @Volatile private var largestMessage = LARGEST_FROM_STRANGER

    private fun start(): PeerConnection {
        val handshakeLimit = loop.after(HANDSHAKE_LIMIT_MS) { if (peerId.isEmpty()) abort() }
        thread(name = "clippie-peer", isDaemon = true) {
            try {
                talk(handshakeLimit)
            } catch (_: IOException) {
                // It broke or never worked. Either way it is over, and that is reported below.
            } catch (_: GeneralSecurityException) {
                // The same: this device's key or the other's certificate cannot be used.
            } catch (_: ProviderException) {
                // The same, as Android's keystore reports it.
            } finally {
                handshakeLimit.cancel()
                closeSocket()
                loop.run(::close)
            }
        }
        return this
    }

    private fun talk(handshakeLimit: SyncLoop.Timer) {
        if (isOutgoing)
            socket.connect(InetSocketAddress(address, port), HANDSHAKE_LIMIT_MS.toInt())
        socket.tcpNoDelay = true
        socket.keepAlive = true
        val secure = identity.newTlsContext().socketFactory.createSocket(socket, address.hostAddress, port, true) as SSLSocket
        secure.useClientMode = isOutgoing
        if (!isOutgoing)
            secure.needClientAuth = true
        secure.enabledProtocols = arrayOf("TLSv1.3")
        secure.startHandshake()
        val provenId = DeviceIdentity.idOf(secure.session.peerCertificates.first())
        val isOpen = loop.runAndWait {
            handshakeLimit.cancel()
            if (!isClosed) {
                peerId = provenId
                since = System.nanoTime()
                thread(name = "clippie-sender", isDaemon = true) { sendMessages(secure) }
                listener.secured(this)
            }
        }
        if (isOpen)
            readMessages(DataInputStream(secure.inputStream.buffered()))
    }

    /** Every message is its length, in four bytes, and then a CBOR map. */
    private fun readMessages(input: DataInputStream) {
        while (true) {
            val length = input.readInt()
            if (length < 0 || length > largestMessage)
                return
            val message = Cbor.decode(ByteArray(length).also(input::readFully)) ?: return
            if (!loop.runAndWait { if (!isClosed) listener.received(this, message) })
                return
        }
    }

    private fun sendMessages(secure: SSLSocket) {
        try {
            val output = DataOutputStream(secure.outputStream.buffered())
            while (true) {
                val body = outgoing.take()
                if (body === GOODBYE)
                    break
                output.writeInt(body.size)
                output.write(body)
                output.flush()
            }
            secure.close()
        } catch (_: IOException) {
            closeSocket()
        }
    }

    fun send(message: Message) {
        outgoing.add(Cbor.encode(message))
    }

    /** It turned out to be one of the user's devices, which may send long copies. */
    fun setTrusted() {
        largestMessage = LARGEST_MESSAGE
    }

    /** Closes once everything sent so far is on its way. */
    fun finish() {
        if (peerId.isEmpty())
            return abort()
        outgoing.add(GOODBYE)
        loop.after(GOODBYE_LIMIT_MS) { abort() }
    }

    fun abort() {
        closeSocket()
        close()
    }

    private fun close() {
        if (isClosed)
            return
        isClosed = true
        outgoing.add(GOODBYE) // Ends the thread that sends.
        listener.closed(this)
    }

    // The plain socket: closing the encrypted one would wait for a message that is being sent.
    private fun closeSocket() {
        try {
            socket.close()
        } catch (_: IOException) {
            // It is gone already.
        }
    }

    companion object {
        /** Room for the longest copy; a stranger gets far less. */
        private const val LARGEST_MESSAGE = 4 * 1024 * 1024
        private const val LARGEST_FROM_STRANGER = 4 * 1024
        private const val HANDSHAKE_LIMIT_MS = 10_000L
        private const val GOODBYE_LIMIT_MS = 5_000L
        private val GOODBYE = ByteArray(0)

        fun connect(identity: DeviceIdentity, loop: SyncLoop, listener: Listener, address: InetAddress, port: Int) =
            PeerConnection(identity, loop, listener, Socket(), address, port, isOutgoing = true).start()

        fun accept(identity: DeviceIdentity, loop: SyncLoop, listener: Listener, socket: Socket) =
            PeerConnection(identity, loop, listener, socket, socket.inetAddress, socket.port, isOutgoing = false).start()
    }
}
