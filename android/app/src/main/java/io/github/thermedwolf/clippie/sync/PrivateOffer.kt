package io.github.thermedwolf.clippie.sync

/**
 * The password on offer to the user's devices, or to that of one friend. It is only sent to those that answer
 * at once: to a device that fell asleep, it would arrive much later.
 */
internal class PrivateOffer(private val loop: SyncLoop, private val friendMissedIt: (id: String) -> Unit) {
    private var text: String? = null
    /** Null when it is for the user's own devices. */
    var friendId: String? = null
        private set
    private var sequence = 0L
    private var since = 0L
    private var limit: SyncLoop.Timer? = null

    fun make(text: String, sequence: Long, friendId: String? = null) {
        forget()
        this.text = text
        this.friendId = friendId
        this.sequence = sequence
        since = System.currentTimeMillis()
        limit = loop.after(LIMIT_MS) {
            forget()
            friendId?.let(friendMissedIt)
        }
    }

    fun textFor(wanted: Long) = text?.takeIf { wanted == sequence && isInTime(since) }

    /** One for a friend stays: it has nothing to do with what the user's own devices get. */
    fun forgetOwn() {
        if (friendId == null)
            forget()
    }

    fun forget() {
        limit?.cancel()
        text = null
        friendId = null
    }

    companion object {
        private const val LIMIT_MS = 3_000L

        /** By the clock on the wall, because timers stand still while a phone sleeps. */
        fun isInTime(since: Long) = System.currentTimeMillis() - since in 0..LIMIT_MS
    }
}
