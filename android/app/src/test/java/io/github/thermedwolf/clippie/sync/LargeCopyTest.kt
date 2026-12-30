package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.Png
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Before
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File
import java.util.concurrent.CountDownLatch

class LargeCopyTest {
    @get:Rule val temporary = TemporaryFolder()

    // --- A device that does not keep to the agreement

    private val answers = mutableListOf<Message>()
    private val images = mutableListOf<ByteArray>()
    private val files = mutableListOf<List<File>>()
    private lateinit var receiver: LargeCopyReceiver
    private val received get() = File(temporary.root, "received").list().orEmpty().toList()

    @Before
    fun makeReceiver() {
        val store = ReceivedFiles(File(temporary.root, "received"), ReceivedFiles.Limits(spareBytes = 0))
        receiver = LargeCopyReceiver(store, isFromFriend = false, object : LargeCopyReceiver.Owner {
            override fun send(message: Message) = answers.plusAssign(message)
            override fun imageArrived(png: ByteArray, moment: LargeCopyReceiver.Moment) = images.plusAssign(png)
            override fun filesArrived(files: List<File>, moment: LargeCopyReceiver.Moment) = this@LargeCopyTest.files.plusAssign(files)
        })
    }

    private fun announce(kind: Any, size: Any, files: Any = emptyList<Any>(), mayTake: Boolean = true): String? {
        receiver.announced(
            messageOf(Type.LARGE, null, Field.SEQUENCE to 5L, Field.KIND to kind, Field.SIZE to size, Field.FILES to files), mayTake,
        )
        return answers.last().type
    }

    private fun part(size: Int, sequence: Long = 5) =
        receiver.partArrived(messageOf(Type.PART, ByteArray(size), Field.SEQUENCE to sequence))

    private fun file(name: Any, size: Any) = mapOf(Field.NAME to name, Field.SIZE to size)

    @Test
    fun badAnnouncementsAreRefused() {
        val refused = listOf(
            announce("image", 0L), announce("image", -1L), announce("image", ClipImage.MAX_BYTES + 1L), announce("image", "many"),
            announce("program", 5L), announce(7L, 5L), announce("image", 5L, mayTake = false),
            announce("files", 5L), announce("files", 5L, "a"), announce("files", 5L, listOf("a")),
            announce("files", 5L, listOf(file("a", "5"))), announce("files", 5L, listOf(file("a", 4L))),
            announce("files", 0L, listOf(file("a", 5L), file("b", -5L))),
            announce("files", -2L, listOf(file("a", Long.MAX_VALUE), file("b", Long.MAX_VALUE))),
            announce("files", 5L, listOf(file("a", 5L)), mayTake = false),
        )
        assertEquals(List(refused.size) { Type.REFUSE }, refused)
        assertEquals(emptyList<String>(), received)
    }

    @Test
    fun moreThanAnnouncedIsAgainstTheRules() {
        announce("image", 5L)
        assertTrue(part(3))
        assertFalse(part(3))
        announce("files", 5L, listOf(file("a", 5L)))
        assertTrue(part(4))
        assertFalse(part(2))
        announce("image", 5L)
        assertFalse(part(0)) // It would be asked for the next one without end.
        announce("image", 5L)
        assertFalse(receiver.partArrived(messageOf(Type.PART, "text", Field.SEQUENCE to 5L)))
        assertTrue(part(100)) // Nothing is expected any more, so it is only ignored.
        assertTrue(images.isEmpty() && files.isEmpty())
        assertEquals(emptyList<String>(), received)
    }

    @Test
    fun whatIsStoppedLeavesNothingBehind() {
        announce("files", 5L, listOf(file("a", 5L)))
        part(3)
        receiver.stopped(messageOf(Type.STOP, null, Field.SEQUENCE to 4L)) // Of another one.
        assertEquals(1, received.size)
        receiver.stopped(messageOf(Type.STOP, null, Field.SEQUENCE to 5L))
        assertEquals(emptyList<String>(), received)
        announce("files", 5L, listOf(file("a", 5L)))
        announce("image", 5L) // Without ending the first.
        assertEquals(emptyList<String>(), received)
    }

    @Test
    fun namesCannotLeaveTheFolder() {
        announce("files", 3L, listOf(file("../../x", 1L), file("/x", 1L), file(7L, 1L)))
        part(3)
        val arrived = files.single()
        assertEquals(listOf(".._.._x", "_x", "file"), arrived.map { it.name })
        assertTrue(arrived.all { it.isFile && it.parentFile!!.parentFile == File(temporary.root, "received") })
    }

    @Test
    fun onlyWhatThereIsCanBeAskedFor() {
        val sent = mutableListOf<Message>()
        var failures = 0
        val sender = LargeCopySender(object : LargeCopySender.Owner {
            override fun send(message: Message) = sent.plusAssign(message)
            override fun nextSequence() = 1L
            override fun answerChanged() {}
            override fun notSent(isImage: Boolean) { failures++ }
        })
        fun answer(type: String, sequence: Long = 1) = sender.handle(messageOf(type, null, Field.SEQUENCE to sequence))
        answer(Type.NEXT)
        assertTrue(sent.isEmpty())
        sender.setReady()
        sender.addImage(ByteArray(3))
        answer(Type.NEXT, sequence = 2)
        assertEquals(listOf(Type.LARGE), sent.map { it.type })
        answer(Type.NEXT)
        answer(Type.NEXT)
        answer(Type.NEXT)
        assertEquals(listOf(Type.LARGE, Type.PART, Type.STOP), sent.map { it.type })
        assertFalse(sender.awaitsAnswer || sender.isBusy)
        assertEquals(1, failures) // It gave up on that image.
        sender.addImage(ByteArray(3))
        answer(Type.REFUSE)
        assertEquals(2, failures)
    }

    // --- Two phones

    private val open = mutableListOf<AutoCloseable>()

    private fun phones(): Pair<TestPhone, TestPhone> {
        val (a, b) = TestPhone("A") to TestPhone("B")
        open += listOf(a, b)
        pair(a, b)
        return a to b
    }

    @After
    fun closeAll() = open.forEach { it.close() }

    @Test
    fun aNewerCopyIsNotReplaced() {
        val (a, b) = phones()
        val png = Png.noise(5, 5, seed = 1)
        val gate = CountDownLatch(1)
        b.checkGate = gate
        a.sync.shareImage(png)
        eventually("it is on its way") { !a.state.isSending }
        aMoment()
        b.sync.copiedHere()
        aMoment()
        gate.countDown()
        eventually("it arrives late") { b.lateImages.size == 1 }
        assertTrue(b.images.isEmpty())
    }

    /** They still wait their turn when the newer copy goes out, and are announced after it. */
    @Test
    fun whatWaitsDoesNotReplaceANewerCopy() {
        val (a, b) = phones()
        a.sync.shareImage(Png.noise(1200, 1000, seed = 1))
        a.sync.shareImage(Png.noise(3, 3, seed = 2))
        a.sync.shareFiles(a.outgoing("a" to ByteArray(5)))
        a.sync.share("newer")
        eventually("all arrive") { b.lateImages.size == 2 && b.lateFiles.size == 1 }
        assertEquals(listOf("newer"), b.copies)
        assertTrue(b.images.isEmpty() && b.files.isEmpty())
    }

    @Test
    fun filesThatWaitForAConnectionDoNotReplaceANewerCopy() {
        val (a, b) = phones()
        b.sync.setActive(false)
        eventually("it is gone") { !a.isConnected }
        a.sync.shareFiles(a.outgoing("a" to ByteArray(5)))
        a.sync.share("newer")
        b.sync.setActive(true)
        eventually("b listens") { b.sync.port != 0 }
        a.sync.deviceFound(b.asFound())
        eventually("the files arrive") { b.lateFiles.size == 1 }
        assertEquals(listOf("newer"), b.lateCopies)
        assertTrue(b.files.isEmpty())
    }

    @Test
    fun imagesKeepTheirOrder() {
        val (a, b) = phones()
        val all = listOf(Png.noise(700, 700, seed = 1), Png.noise(3, 3, seed = 2), Png.noise(400, 400, seed = 3))
        all.forEach(a.sync::shareImage)
        eventually("all arrive") { b.images.size == 3 }
        assertTrue(all.indices.all { b.images[it].contentEquals(all[it]) })
        assertTrue(b.lateImages.isEmpty())
    }

    @Test
    fun filesDoNotWaitForAnAbsentDevice() {
        val (a, b) = phones()
        b.sync.setActive(false)
        eventually("it is gone") { !a.isConnected }
        a.sync.shareFiles(a.outgoing("a" to ByteArray(5)))
        eventually("they are waiting") { a.state.isSending }
        eventually("that is told", limitMs = 20_000) { a.filesNotSent.get() == 1 }
        eventually("the copies for sending are gone") { a.outgoingFolders == 0 }
        assertFalse(a.state.isSending)
    }

    @Test
    fun nothingGoesToADeviceThatIsTurnedOff() {
        val (a, b) = phones()
        assertTrue(a.state.yours.single().takesFiles)
        b.sync.setSync(a.sync.id, false)
        eventually("the other side knows") { !a.state.yours.single().takesFiles }
        a.sync.shareImage(Png.noise(5, 5, seed = 1))
        a.sync.shareFiles(a.outgoing("a" to ByteArray(5)))
        aMoment()
        assertTrue(b.images.isEmpty() && b.files.isEmpty())
        assertEquals(0, a.outgoingFolders)
    }
}
