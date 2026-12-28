package io.github.thermedwolf.clippie.sync

/**
 * The password on offer to the other devices. It is only sent to those that answer
 * at once: to a device that fell asleep, it would arrive much later.
 */
internal class PrivateOffer(private val loop: SyncLoop) {
    private var text: String? = null
    private var sequence = 0L
    private var since = 0L
    private var limit: SyncLoop.Timer? = null

    fun make(text: String, sequence: Long) {
        forget()
        this.text = text
        this.sequence = sequence
        since = System.currentTimeMillis()
        limit = loop.after(LIMIT_MS, ::forget)
    }

    fun textFor(wanted: Long) = text?.takeIf { wanted == sequence && isInTime(since) }

    fun forget() {
        limit?.cancel()
        text = null
    }

    companion object {
        private const val LIMIT_MS = 3_000L

        /** By the clock on the wall, because timers stand still while a phone sleeps. */
        fun isInTime(since: Long) = System.currentTimeMillis() - since in 0..LIMIT_MS
    }
}
