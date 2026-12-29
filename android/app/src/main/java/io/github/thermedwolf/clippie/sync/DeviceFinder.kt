package io.github.thermedwolf.clippie.sync

import org.json.JSONException
import org.json.JSONObject
import java.io.IOException
import java.net.DatagramPacket
import java.net.DatagramSocket
import java.net.InetAddress
import java.net.InetSocketAddress
import kotlin.concurrent.thread

/** A Clippie seen on the network. Nothing in it is proven yet. */
data class FoundDevice(
    val id: String,
    /** Empty when it does not want to be listed. */
    val name: String,
    val port: Int,
    val address: InetAddress? = null,
    val look: DeviceLook = DeviceLook(),
)

/**
 * Finds other Clippies on the local network. A device calls out when it starts,
 * changes network or searches, and the others answer. In between it is silent.
 */
class DeviceFinder(private val loop: SyncLoop, private val onFound: (FoundDevice) -> Unit) {
    /** What this device tells the others. Its name is empty when it does not want to be listed. */
    var name = ""
    var look = DeviceLook(OWN_KIND)

    private var id = ""
    private var connectionPort = 0
    private var socket: DatagramSocket? = null
    private var repeat: SyncLoop.Timer? = null
    private var answer: SyncLoop.Timer? = null

    fun start(id: String, connectionPort: Int) {
        this.id = id
        this.connectionPort = connectionPort
        if (socket != null)
            return
        val opened = open() ?: return
        socket = opened
        thread(name = "clippie-finder", isDaemon = true) { readPackets(opened) }
    }

    private fun open(): DatagramSocket? {
        val opened = DatagramSocket(null)
        return try {
            opened.reuseAddress = true
            opened.broadcast = true
            opened.bind(InetSocketAddress(ANY_ADDRESS, PORT))
            opened
        } catch (_: IOException) {
            opened.close()
            null
        }
    }

    fun stop() {
        repeat?.cancel()
        answer?.cancel()
        answer = null
        socket?.close()
        socket = null
    }

    /** Calls out a few times, because the network may lose a message. */
    fun callOut(repeats: Int = REPEATS) {
        repeat?.cancel()
        if (socket == null)
            return
        broadcast(asks = true)
        if (repeats > 0)
            repeat = loop.after(REPEAT_MS) { callOut(repeats - 1) }
    }

    private fun readPackets(socket: DatagramSocket) {
        val packet = DatagramPacket(ByteArray(LARGEST_PACKET + 1), LARGEST_PACKET + 1)
        while (true) {
            try {
                packet.length = LARGEST_PACKET + 1
                socket.receive(packet)
            } catch (_: IOException) {
                if (socket.isClosed)
                    return
                continue
            }
            val call = readPacket(packet.data.copyOf(packet.length)) ?: continue
            val device = call.device.copy(address = packet.address)
            if (!loop.runAndWait { heard(device, call.asks) })
                return
        }
    }

    private fun heard(device: FoundDevice, asks: Boolean) {
        if (device.id == id || socket == null)
            return
        // One answer serves everyone who asked in this time.
        if (asks && answer == null)
            answer = loop.after(ANSWER_DELAY_MS) {
                answer = null
                broadcast(asks = false)
            }
        onFound(device)
    }

    private fun broadcast(asks: Boolean) {
        val packet = packetFor(FoundDevice(id, name, connectionPort, look = look), asks)
        val current = socket ?: return
        // Sending from the loop is fine: a datagram does not wait for the other side.
        for (address in LocalNetwork.broadcastAddresses()) {
            try {
                current.send(DatagramPacket(packet, packet.size, address, PORT))
            } catch (_: IOException) {
                // This network just went away; the next change of network calls out again.
            }
        }
    }

    class Call(val device: FoundDevice, val asks: Boolean)

    companion object {
        const val PORT = 47653
        private const val PROTOCOL_VERSION = 1
        private const val LONGEST_NAME = 40
        private const val LARGEST_PACKET = 1024
        private const val REPEATS = 2
        private const val REPEAT_MS = 1200L
        private const val ANSWER_DELAY_MS = 150L
        internal val ANY_ADDRESS: InetAddress = InetAddress.getByAddress(ByteArray(4))

        private val HIDDEN = setOf(
            CharCategory.CONTROL, CharCategory.FORMAT, CharCategory.SURROGATE, CharCategory.PRIVATE_USE, CharCategory.UNASSIGNED,
        )
        private val SPACES = Regex("\\s+")

        fun packetFor(device: FoundDevice, asks: Boolean): ByteArray {
            val packet = JSONObject().put("clippie", PROTOCOL_VERSION).put("id", device.id).put("port", device.port).put("asks", asks)
            if (device.name.isNotEmpty())
                packet.put("name", device.name).put("kind", device.look.kind.savedName).put("bar", device.look.barSide.savedName)
                    .put("color", device.look.accent)
            return packet.toString().toByteArray()
        }

        fun readPacket(packet: ByteArray): Call? {
            if (packet.size > LARGEST_PACKET)
                return null
            val fields = try {
                JSONObject(packet.decodeToString())
            } catch (_: JSONException) {
                return null
            }
            val id = fields.optString("id")
            val port = fields.optInt("port")
            if (fields.optInt("clippie") != PROTOCOL_VERSION || !DeviceIdentity.isId(id) || port !in 1..65535)
                return null
            val name = cleanName(fields.optString("name"))
            val look = DeviceLook.of(fields.optString("kind"), fields.optString("bar"), fields.optString("color"))
            return Call(FoundDevice(id, name, port, look = look), fields.optBoolean("asks"))
        }

        /** Names come from strangers: no line breaks, hidden characters or endless text. */
        fun cleanName(name: String) =
            name.filter { it.isWhitespace() || it.category !in HIDDEN }.replace(SPACES, " ").trim().take(LONGEST_NAME)
    }
}
