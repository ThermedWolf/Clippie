package io.github.thermedwolf.clippie.sync

import java.net.InetAddress

/** One of the user's devices: what is known about it, and what still has to go there. */
internal class YourDeviceLink(val id: String, var name: String) {
    var kind = DeviceKind.UNKNOWN
    var sync = true
    var syncThere = true
    var sharesPrivate = true // Only counts when the user shares private copies at all.
    var address: InetAddress? = null
    var port = 0

    var connection: PeerConnection? = null
    var attempt: PeerConnection? = null
    var retry: SyncLoop.Timer? = null
    var retries = 0

    var confirmLimit: SyncLoop.Timer? = null
    private val waiting = ArrayDeque<String>()
    private val unconfirmed = sortedMapOf<Long, String>()

    /** The password it was told to send, and when. */
    var wantedPassword: WantedPassword? = null

    class WantedPassword(val sequence: Long, val since: Long)

    val mayHavePrivate get() = sync && syncThere && sharesPrivate && connection != null
    val hasUnconfirmed get() = unconfirmed.isNotEmpty()
    val hasWaiting get() = waiting.isNotEmpty()

    fun keepWaiting(text: String) {
        waiting.remove(text)
        waiting.addLast(text)
        if (waiting.size > MOST_WAITING_COPIES)
            waiting.removeFirst()
    }

    fun takeWaiting(): List<String> = waiting.toList().also { waiting.clear() }

    fun sent(sequence: Long, text: String) {
        unconfirmed[sequence] = text
    }

    fun confirmed(sequence: Long) {
        unconfirmed.remove(sequence)
    }

    /** What was not confirmed goes again, oldest first. */
    fun connectionLost() {
        confirmLimit?.cancel()
        confirmLimit = null
        waiting.addAll(0, unconfirmed.values)
        unconfirmed.clear()
    }

    fun forgetCopies() {
        waiting.clear()
        unconfirmed.clear()
        confirmLimit?.cancel()
        confirmLimit = null
    }

    fun forgetWaiting() = waiting.clear()

    fun toSaved() = SavedDevice(id, name, kind, sync, sharesPrivate, address, port)

    fun toShown() = YourDevice(
        id, name, kind,
        when {
            connection == null -> DeviceStatus.NOT_CONNECTED
            syncThere -> DeviceStatus.CONNECTED
            else -> DeviceStatus.TURNED_OFF_THERE
        },
        sync, sharesPrivate,
    )

    companion object {
        /** Copies made while a device is away that it still gets later. */
        const val MOST_WAITING_COPIES = 9
    }
}
