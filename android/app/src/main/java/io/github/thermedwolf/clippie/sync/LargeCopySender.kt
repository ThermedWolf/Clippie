package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.OutgoingFiles

/**
 * Sends images and files to one device, one after the other, as the desktop's
 * large_copy_sender.cpp does. The other side asks for each part, so texts and passwords go
 * in between, and a slow device is never flooded. Used on the loop.
 */
internal class LargeCopySender(private val owner: Owner) {
    interface Owner {
        fun send(message: Message)
        fun nextSequence(): Long
        /** What [awaitsAnswer] says may be different now. */
        fun answerChanged()
        /** It will not go again. */
        fun notSent(isImage: Boolean)
    }

    private class LargeCopy(val png: ByteArray?, val files: OutgoingFiles?, var late: Boolean) {
        var attempts = 0
        val size = png?.size?.toLong() ?: files!!.size
        fun part(start: Long): ByteArray? =
            png?.copyOfRange(start.toInt(), minOf(start + PART_BYTES, size).toInt()) ?: files?.read(start, PART_BYTES)
    }

    private val waiting = ArrayDeque<LargeCopy>()
    private var current: LargeCopy? = null
    private var sequence = 0L
    private var sent = 0L
    private var isReady = false

    /** Whether the next move is up to the other device. */
    var awaitsAnswer = false
        private set
    val hasFiles get() = current?.files != null || waiting.any { it.files != null }
    /** Whether anything can go on its way now. */
    val isBusy get() = current != null || hasFiles

    fun addImage(png: ByteArray) {
        waiting.removeAll { it.png.contentEquals(png) }
        waiting += LargeCopy(png, null, late = !isReady)
        limitWaiting()
        sendNext()
    }

    /** They wait only for a connection that is being made: the caller ends that with [dropWaitingFiles]. */
    fun addFiles(files: OutgoingFiles) {
        files.keep()
        waiting += LargeCopy(null, files, late = false)
        sendNext()
    }

    private fun limitWaiting() {
        while (waiting.count { it.png != null } > MOST_WAITING || waiting.sumOf { it.png?.size?.toLong() ?: 0 } > MOST_WAITING_BYTES)
            waiting.removeAt(waiting.indexOfFirst { it.png != null })
    }

    /** The device is there, and takes copies. */
    fun setReady() {
        isReady = true
        sendNext()
    }

    /** It is gone. An image goes again later, and files do not. */
    fun setAway() {
        isReady = false
        val interrupted = current
        finishCurrent()
        val givesUp = interrupted?.png != null && interrupted.attempts >= MOST_ATTEMPTS
        if (interrupted?.png != null && !givesUp)
            waiting.addFirst(interrupted)
        waiting.filter { it.png != null }.forEach { it.late = true }
        if (givesUp || interrupted?.files != null)
            owner.notSent(isImage = givesUp)
    }

    /** Files that did not leave in time. */
    fun dropWaitingFiles() {
        if (removeWaitingFiles())
            owner.notSent(isImage = false)
    }

    private fun removeWaitingFiles(): Boolean {
        val files = waiting.mapNotNull { it.files }
        waiting.removeAll { it.files != null }
        files.forEach { it.release() }
        return files.isNotEmpty()
    }

    /** Something newer was copied, so what still waits must not replace it there. */
    fun overtake() {
        waiting.forEach { it.late = true }
        current?.late = true
    }

    fun forgetImages() {
        waiting.removeAll { it.png != null }
        if (current?.png != null)
            stopCurrent()
    }

    fun forgetFiles() {
        removeWaitingFiles()
        if (current?.files != null)
            stopCurrent()
    }

    /** Also what is on its way. */
    fun forget() {
        waiting.removeAll { it.png != null }
        removeWaitingFiles()
        stopCurrent()
    }

    private fun stopCurrent() {
        if (current == null)
            return
        if (isReady)
            owner.send(messageOf(Type.STOP, null, Field.SEQUENCE to sequence))
        finishCurrent()
        sendNext()
    }

    private fun finishCurrent() {
        current?.files?.release()
        current = null
        setAwaiting(false)
    }

    private fun dropCurrent() {
        val wasImage = current?.png != null
        finishCurrent()
        owner.notSent(wasImage)
        sendNext()
    }

    private fun setAwaiting(awaits: Boolean) {
        if (awaitsAnswer == awaits)
            return
        awaitsAnswer = awaits
        owner.answerChanged()
    }

    private fun sendNext() {
        if (!isReady || current != null)
            return
        val copy = waiting.removeFirstOrNull() ?: return
        current = copy
        copy.attempts++
        sequence = owner.nextSequence()
        sent = 0
        val announcement = messageOf(
            Type.LARGE, null, Field.SEQUENCE to sequence, Field.SIZE to copy.size, Field.LATE to copy.late,
            Field.KIND to if (copy.png != null) LargeKind.IMAGE else LargeKind.FILES,
        )
        val files = copy.files?.announced?.map { mapOf(Field.NAME to it.name, Field.SIZE to it.size) }
        ask(if (files == null) announcement else announcement + (Field.FILES to files))
    }

    private fun ask(message: Message) {
        owner.send(message)
        setAwaiting(true)
    }

    /** Its answers to what this one sends. Others are ignored. */
    fun handle(message: Message) {
        val copy = current ?: return
        if (!awaitsAnswer || message.sequence != sequence)
            return
        when (message.type) {
            Type.NEXT -> {
                setAwaiting(false)
                // Null when it wants more than there is, or when a file cannot be read.
                val part = if (sent < copy.size) copy.part(sent) else null
                if (part == null) {
                    owner.send(messageOf(Type.STOP, null, Field.SEQUENCE to sequence))
                    dropCurrent()
                    return
                }
                sent += part.size
                ask(messageOf(Type.PART, part, Field.SEQUENCE to sequence))
            }
            Type.CONFIRM -> {
                finishCurrent()
                sendNext()
            }
            Type.REFUSE -> dropCurrent()
        }
    }

    companion object {
        const val PART_BYTES = 512 * 1024
        /** For a device that is away. They are in memory all that time, of which a phone has less. */
        const val MOST_WAITING = 9
        const val MOST_WAITING_BYTES = 25L * 1024 * 1024
        /** An image that ends the connection each time must not keep doing that. */
        private const val MOST_ATTEMPTS = 3
    }
}
