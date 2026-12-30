package io.github.thermedwolf.clippie.sync

/**
 * The passwords on offer: one to the user's devices, and one to that of each friend. They are only sent to those
 * that answer at once: to a device that fell asleep, one would arrive much later.
 */
internal class PrivateOffers(private val loop: SyncLoop, private val friendMissedIt: (id: String) -> Unit) {
    private class Offer(val text: String, val sequence: Long, val since: Long)

    /** By the id of the friend's device. The one for the user's own devices has no id. */
    private val offers = mutableMapOf<String?, Offer>()

    fun make(text: String, sequence: Long, friendId: String? = null) {
        val offer = Offer(text, sequence, System.currentTimeMillis())
        offers[friendId] = offer
        loop.after(LIMIT_MS) {
            // Another one can be on offer by now. That one replaces this on the clipboard there anyway.
            if (offers[friendId] === offer) {
                offers -= friendId
                friendId?.let(friendMissedIt)
            }
        }
    }

    fun textFor(wanted: Long, friendId: String?) = offers[friendId]?.takeIf { it.sequence == wanted && isInTime(it.since) }?.text

    fun forgetOwn() = forget(null)

    fun forget(friendId: String?) {
        offers -= friendId
    }

    companion object {
        private const val LIMIT_MS = 3_000L

        /** By the clock on the wall, because timers stand still while a phone sleeps. */
        fun isInTime(since: Long) = System.currentTimeMillis() - since in 0..LIMIT_MS
    }
}
