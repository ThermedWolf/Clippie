package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.Png
import org.junit.After
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeNotNull
import org.junit.Before
import org.junit.Test
import java.io.File
import java.net.InetAddress
import java.nio.file.Files
import java.security.MessageDigest
import java.util.concurrent.CopyOnWriteArrayList
import kotlin.concurrent.thread
import kotlin.random.Random

/** The phone against the desktop's own code (tests/sync_peer.cpp). bin/android builds and passes it. */
class DesktopTest {
    private class Desktop(program: String) : AutoCloseable {
        private val process = ProcessBuilder(program).redirectError(ProcessBuilder.Redirect.INHERIT).start()
        private val commands = process.outputStream.bufferedWriter()
        val reports = CopyOnWriteArrayList<List<String>>()
        val id get() = reports.first { it[0] == "ready" }[1]
        private val port get() = reports.first { it[0] == "ready" }[2].toInt()

        init {
            thread(isDaemon = true) { process.inputStream.bufferedReader().forEachLine { reports += it.split(" ") } }
            eventually("the desktop starts") { reports.isNotEmpty() }
        }

        fun tell(vararg words: String) {
            commands.write(words.joinToString(" ") + "\n")
            commands.flush()
        }

        fun share(kind: String, text: String) = tell(kind, text.toByteArray().joinToString("") { "%02x".format(it) })
        fun received(kind: String) = reports.filter { it[0] == kind }
            .map { it[1].chunked(2).map { byte -> byte.toInt(16).toByte() }.toByteArray().decodeToString() }
        val state get() = reports.lastOrNull { it[0] == "state" }.orEmpty()
        val isConnected get() = state.getOrNull(3) == "1"
        val hasFriend get() = reports.lastOrNull { it[0] == "friend" }?.get(1) == "1"
        fun asFound() = FoundDevice(id, "Desktop", port, InetAddress.getLoopbackAddress(), DeviceLook(DeviceKind.LAPTOP))

        override fun close() {
            commands.close()
            process.destroy()
        }
    }

    private lateinit var desktop: Desktop
    private lateinit var phone: TestPhone

    @Before
    fun start() {
        val program = System.getenv("CLIPPIE_SYNC_PEER")
        assumeNotNull(program)
        desktop = Desktop(program!!)
        phone = TestPhone("Phone")
    }

    @After
    fun stop() {
        if (::phone.isInitialized)
            phone.close()
        if (::desktop.isInitialized)
            desktop.close()
    }

    private fun String.withoutSpace() = replace(" ", "")

    private fun addFromPhone() {
        phone.sync.deviceFound(desktop.asFound())
        phone.sync.add(desktop.id)
        eventually("the desktop asks") { desktop.state.getOrNull(1) == "asked" }
        eventually("the phone shows a code") { phone.state.asked?.code?.isNotEmpty() == true }
        assertEquals(desktop.state[2], phone.state.asked!!.code.withoutSpace())
        desktop.tell("accept")
        eventually("the phone confirms") { phone.state.asked?.isConfirming == true }
        phone.sync.confirmAdding()
        eventually("both are connected") { phone.isConnected && desktop.isConnected }
    }

    @Test
    fun isAddedFromThePhone() {
        addFromPhone()
        assertEquals("phone", desktop.state[4])
        val text = "Regel één\nzweite Zeile 🎉"
        phone.sync.share(text)
        desktop.share("share", text.reversed())
        eventually("both copies arrive") { desktop.received("copy") == listOf(text) && phone.copies == listOf(text.reversed()) }
        assertEquals(DeviceKind.LAPTOP, phone.state.yours.single().look.kind)
        assertEquals(listOf(CopySender(DeviceLook(DeviceKind.LAPTOP))), phone.senders)
    }

    @Test
    fun isAddedFromTheDesktop() {
        desktop.tell("found", phone.sync.id, phone.sync.port.toString())
        desktop.tell("add", phone.sync.id)
        eventually("the phone asks") { phone.state.request != null }
        val request = phone.state.request!!
        eventually("the desktop shows a code") { desktop.state.getOrNull(2) == request.code.withoutSpace() }
        assertEquals("Desktop", request.name)
        phone.sync.acceptRequest(request.code)
        eventually("the desktop confirms") { desktop.state[1] == "confirming" }
        desktop.tell("confirm")
        eventually("both are connected") { phone.isConnected && desktop.isConnected }
        assertEquals(DeviceKind.LAPTOP, phone.state.yours.single().look.kind)
    }

    @Test
    fun bothTellWhereTheirBarIsAndItsColor() {
        phone.sync.setLook(BarSide.LEFT, "#E85D9E")
        desktop.tell("bar", "bottom")
        desktop.tell("color", "#3FB97F")
        addFromPhone()
        eventually("both know") { desktop.showsPhone("left", "#E85D9E") && phone.shows(BarSide.BOTTOM, "#3FB97F") }
        phone.sync.setLook(BarSide.RIGHT, "#F2C230")
        desktop.tell("bar", "right")
        desktop.tell("color", "#4C8DFF")
        eventually("both see it change") { desktop.showsPhone("right", "#F2C230") && phone.shows(BarSide.RIGHT, "#4C8DFF") }
        desktop.share("share", "hello")
        eventually("the copy arrives") { phone.copies == listOf("hello") }
        assertEquals(listOf(CopySender(DeviceLook(DeviceKind.LAPTOP, BarSide.RIGHT, "#4C8DFF"))), phone.senders)
    }

    private fun Desktop.showsPhone(barSide: String, accent: String) = state.drop(5) == listOf(barSide, accent)

    private fun TestPhone.shows(barSide: BarSide, accent: String) =
        state.yours.single().look == DeviceLook(DeviceKind.LAPTOP, barSide, accent)

    @Test
    fun sharesTheLongestCopy() {
        addFromPhone()
        val longest = "€".repeat(DeviceSync.MAX_TEXT_LENGTH)
        phone.sync.share(longest)
        eventually("it arrives on the desktop") { desktop.received("copy") == listOf(longest) }
        desktop.share("share", longest)
        eventually("it arrives on the phone") { phone.copies == listOf(longest) }
    }

    @Test
    fun sharesPasswordsBothWays() {
        addFromPhone()
        phone.sync.sharePrivate("from the phone")
        desktop.share("private", "from the desktop")
        eventually("both arrive") {
            desktop.received("private") == listOf("from the phone") && phone.privateCopies == listOf("from the desktop")
        }
        assertEquals(listOf(CopySender(DeviceLook(DeviceKind.LAPTOP))), phone.senders)
        assertTrue(desktop.received("copy").isEmpty() && phone.copies.isEmpty())
    }

    @Test
    fun catchesUpAfterThePhoneWasAway() {
        addFromPhone()
        phone.sync.setActive(false)
        eventually("the desktop notices") { !desktop.isConnected }
        desktop.share("share", "missed")
        phone.sync.setActive(true)
        eventually("the missed copy arrives") { phone.lateCopies == listOf("missed") }
        assertTrue(phone.copies.isEmpty())
    }

    private fun File.asWord() = path.toByteArray().joinToString("") { "%02x".format(it) }
    private fun ByteArray.sha256() = MessageDigest.getInstance("SHA-256").digest(this).joinToString("") { "%02x".format(it) }

    @Test
    fun sharesImagesBothWays() {
        addFromPhone()
        val large = Png.noise(900, 700, seed = 1) // Takes several parts.
        val small = Png.noise(3, 2, seed = 2)
        phone.sync.shareImage(large)
        phone.sync.share("in between")
        // The text is newer, so the image must not replace it.
        eventually("it arrives on the desktop") { desktop.reports.any { it[0] == "image" && it[1] == large.sha256() && it[2] == "late" } }
        eventually("the text as well") { desktop.received("copy") == listOf("in between") }
        phone.sync.shareImage(small)
        eventually("the next one is new") { desktop.reports.any { it[0] == "image" && it[1] == small.sha256() && it[2] == "new" } }
        for (png in listOf(large, small)) {
            val file = File.createTempFile("clippie", ".png").apply { writeBytes(png) }
            desktop.tell("image", file.asWord())
            eventually("it arrives on the phone") { phone.images.lastOrNull().contentEquals(png) }
            file.delete()
        }
    }

    @Test
    fun sharesFilesBothWays() {
        addFromPhone()
        val content = Random(3).nextBytes(1_500_000)
        val folder = Files.createTempDirectory("clippie-files").toFile()
        val names = listOf("één bestand 🎉.bin", "empty.txt")
        val files = names.map { File(folder, it) }
        files[0].writeBytes(content)
        files[1].writeBytes(ByteArray(0))
        desktop.tell("files", files[0].asWord(), files[1].asWord())
        eventually("they arrive on the phone") { phone.files.size == 1 }
        assertEquals(names, phone.files.single().map { it.name })
        assertArrayEquals(content, phone.files.single()[0].readBytes())
        assertEquals(0L, phone.files.single()[1].length())

        phone.sync.shareFiles(phone.outgoing(names[0] to content, names[1] to ByteArray(0)))
        eventually("they arrive on the desktop") { desktop.received("file").size == 2 }
        val arrived = desktop.received("file").map(::File)
        assertEquals(names, arrived.map { it.name })
        assertArrayEquals(content, arrived[0].readBytes())
        eventually("the copies for sending are gone") { phone.outgoingFolders == 0 }
        assertEquals(0, phone.filesNotSent.get())
        folder.deleteRecursively()
    }

    @Test
    fun imagesWaitForAnAbsentPhone() {
        addFromPhone()
        phone.sync.setActive(false)
        eventually("the desktop notices") { !desktop.isConnected }
        val png = Png.noise(20, 20, seed = 4)
        val file = File.createTempFile("clippie", ".png").apply { writeBytes(png) }
        desktop.tell("image", file.asWord())
        aMoment()
        phone.sync.setActive(true)
        eventually("it arrives late") { phone.lateImages.singleOrNull().contentEquals(png) }
        assertTrue(phone.images.isEmpty())
        file.delete()
    }

    private fun befriendFromPhone() {
        phone.sync.deviceFound(desktop.asFound())
        phone.sync.add(desktop.id, isFriend = true)
        eventually("the desktop asks") { desktop.state.getOrNull(1) == "asked-friend" }
        eventually("the phone shows a code") { phone.state.asked?.code?.isNotEmpty() == true }
        desktop.tell("accept")
        eventually("the phone confirms") { phone.state.asked?.isConfirming == true }
        phone.sync.confirmAdding()
        eventually("both are connected") { phone.hasFriend && desktop.hasFriend }
    }

    @Test
    fun sendsAFriendOnlyWhatIsPicked() {
        befriendFromPhone()
        assertTrue(phone.state.yours.isEmpty())
        val png = Png.noise(300, 200, seed = 5)
        val image = File.createTempFile("clippie", ".png").apply { writeBytes(png) }
        phone.sync.share("only for my own devices")
        desktop.share("share", "only for the desktop's own")
        phone.sync.shareImage(png)
        desktop.tell("image", image.asWord())
        phone.sync.sharePrivate("my password")
        desktop.share("private", "the desktop's password")
        aMoment()
        phone.sync.sendTo(desktop.id, "to the desktop")
        desktop.tell("send", phone.sync.id, "to the phone".toByteArray().joinToString("") { "%02x".format(it) })
        eventually("both texts arrive") { desktop.received("copy") == listOf("to the desktop") && phone.copies == listOf("to the phone") }
        phone.sync.sendPrivateTo(desktop.id, "a password")
        desktop.tell("sendprivate", phone.sync.id, "another".toByteArray().joinToString("") { "%02x".format(it) })
        eventually("both passwords arrive") { desktop.received("private") == listOf("a password") && phone.privateCopies == listOf("another") }
        assertTrue(phone.images.isEmpty() && desktop.reports.none { it[0] == "image" })
        phone.sync.sendImageTo(desktop.id, png)
        desktop.tell("sendimage", phone.sync.id, image.asWord())
        eventually("both images arrive") {
            phone.images.singleOrNull().contentEquals(png) && desktop.reports.count { it[0] == "image" && it[1] == png.sha256() } == 1
        }
        phone.sync.sendFilesTo(desktop.id, phone.outgoing("note.txt" to byteArrayOf(1, 2, 3)))
        eventually("the file arrives") { desktop.received("file").size == 1 }
        assertEquals(setOf("Desktop"), phone.senders.map { it.friendName }.toSet())
        assertTrue(phone.missedByFriends.isEmpty())
        image.delete()
    }

    @Test
    fun isAFriendAskedFromTheDesktop() {
        desktop.tell("found", phone.sync.id, phone.sync.port.toString())
        desktop.tell("befriend", phone.sync.id)
        eventually("the phone asks") { phone.state.request != null }
        assertTrue(phone.state.request!!.isFriend)
        phone.sync.acceptRequest(phone.state.request!!.code)
        eventually("the desktop confirms") { desktop.state[1] == "confirming" }
        desktop.tell("confirm")
        eventually("both are connected") { phone.hasFriend && desktop.hasFriend }
        assertTrue(phone.state.yours.isEmpty())
        phone.sync.remove(desktop.id)
        eventually("the desktop forgot") { desktop.reports.last { it[0] == "friend" }[1] == "-" }
    }

    @Test
    fun isRemovedFromEitherSide() {
        addFromPhone()
        desktop.tell("remove", phone.sync.id)
        eventually("the phone forgot") { phone.state.yours.isEmpty() }
    }

    @Test
    fun removesItself() {
        addFromPhone()
        phone.sync.remove(desktop.id)
        eventually("the desktop forgot") { desktop.state.getOrNull(3) == "-" }
    }
}
