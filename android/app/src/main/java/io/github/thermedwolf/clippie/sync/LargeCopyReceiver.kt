package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.AnnouncedFile
import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import java.io.File

/**
 * Receives images and files from one device, as the desktop's large_copy_receiver.cpp does.
 * It agrees on the size first, asks for each part, and never takes more than that. Used on
 * the loop.
 */
internal class LargeCopyReceiver(private val store: ReceivedFiles, private val isFromFriend: Boolean, private val owner: Owner) {
    interface Owner {
        fun send(message: Message)
        /** Not checked yet: anything can be in it. */
        fun imageArrived(png: ByteArray, moment: Moment)
        fun filesArrived(files: List<File>, moment: Moment)
    }

    /** Whether something newer was copied since. [isLate] copies only belong in the history. */
    class Moment(var isLate: Boolean)

    private class Arriving(val sequence: Long, val size: Long, val moment: Moment, val files: ReceivedFiles.Arriving?) {
        val image = if (files == null) ByteArray(size.toInt()) else null
        var arrived = 0L
    }

    private var arriving: Arriving? = null

    /** [mayTake] is false while this device takes no copies. */
    fun announced(message: Message, mayTake: Boolean) {
        forget() // The other side sends one at a time.
        val size = message[Field.SIZE] as? Long ?: -1
        val moment = Moment(message[Field.LATE] == true)
        val copy = when {
            !mayTake -> null
            message[Field.KIND] == LargeKind.IMAGE && size in 1..ClipImage.MAX_BYTES -> Arriving(message.sequence, size, moment, null)
            message[Field.KIND] == LargeKind.FILES -> beginFiles(message, size)?.let { Arriving(message.sequence, size, moment, it) }
            else -> null
        }
        arriving = copy
        when {
            copy == null -> answer(Type.REFUSE, message.sequence)
            size == 0L -> finish(copy) // Empty files.
            else -> answer(Type.NEXT, copy.sequence)
        }
    }

    private fun beginFiles(message: Message, size: Long): ReceivedFiles.Arriving? {
        val files = (message[Field.FILES] as? List<*>).orEmpty().map { file ->
            val fields = file as? Map<*, *> ?: return null
            AnnouncedFile(fields[Field.NAME] as? String ?: "", fields[Field.SIZE] as? Long ?: return null)
        }
        // The store refuses sizes that are too large, so only then this sum means something.
        val begun = store.begin(files, isFromFriend) ?: return null
        if (files.sumOf { it.size } == size)
            return begun
        begun.discard()
        return null
    }

    private fun answer(type: String, sequence: Long) = owner.send(messageOf(type, null, Field.SEQUENCE to sequence))

    /** False when the other side breaks the agreement. */
    fun partArrived(message: Message): Boolean {
        val copy = arriving
        if (copy == null || copy.sequence != message.sequence)
            return true // It was on its way when this side stopped.
        val data = message[Field.VALUE] as? ByteArray
        if (data == null || data.isEmpty() || data.size > copy.size - copy.arrived) {
            forget()
            return false
        }
        if (copy.files?.write(data) == false) {
            forget()
            answer(Type.REFUSE, copy.sequence)
            return true
        }
        copy.image?.let { data.copyInto(it, copy.arrived.toInt()) }
        copy.arrived += data.size
        if (copy.arrived == copy.size)
            finish(copy)
        else
            answer(Type.NEXT, copy.sequence)
        return true
    }

    private fun finish(copy: Arriving) {
        val files = copy.files?.finish()
        if (copy.files != null && files == null) {
            forget()
            answer(Type.REFUSE, copy.sequence)
            return
        }
        arriving = null
        answer(Type.CONFIRM, copy.sequence)
        if (files != null)
            owner.filesArrived(files, copy.moment)
        else
            owner.imageArrived(copy.image!!, copy.moment)
    }

    fun stopped(message: Message) {
        if (arriving?.sequence == message.sequence)
            forget()
    }

    fun forget() {
        arriving?.files?.discard()
        arriving = null
    }

    /** Something newer was copied, so what arrives now must not replace it. */
    fun overtake() {
        arriving?.moment?.isLate = true
    }
}
