package io.github.thermedwolf.clippie.sync

import java.net.InetAddress

/** One of the user's devices, or that of a friend: what is known about it, and what still has to go there. */
internal class YourDeviceLink(val id: String, var name: String, val isFriend: Boolean) {
    lateinit var sender: LargeCopySender
    lateinit var receiver: LargeCopyReceiver
    var look = DeviceLook()
    var sync = true
    var syncThere = true
    var sharesPrivate = true // Only counts when the user shares private copies at all.
    /** Which large copies it takes. Remembered while it is away. */
    var takes = emptySet<String>()
    /** Since it connected. An older Clippie never says what it takes. */
    var toldTakes = false
    /** The last thing it says after connecting; before that, not everything about it is known. */
    var toldSync = false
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

    /** Whether it gets every copy. */
    val syncs get() = !isFriend && sync && syncThere
    val mayHavePrivate get() = syncs && sharesPrivate && connection != null
    val isConnected get() = connection != null && toldSync
    val asSender get() = CopySender(look, name.takeIf { isFriend })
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
        sender.setAway() // First, since it changes the limit.
        receiver.forget()
        toldTakes = false
        toldSync = false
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

    fun toSaved() = SavedDevice(id, name, look, sync, sharesPrivate, takes, address, port, isFriend)

    fun toShown() = YourDevice(
        id, name, look,
        when {
            !isConnected -> DeviceStatus.NOT_CONNECTED
            syncThere -> DeviceStatus.CONNECTED
            else -> DeviceStatus.TURNED_OFF_THERE
        },
        sync, sharesPrivate, takesFiles = mayTake(LargeKind.FILES),
    )

    fun toShownFriend() = FriendsDevice(id, name, look, isConnected)

    fun mayTake(kind: String) = syncs && kind in takes

    companion object {
        /** Copies made while a device is away that it still gets later. */
        const val MOST_WAITING_COPIES = 9
    }
}
