package io.github.thermedwolf.clippie.sync

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertTrue
import org.junit.Assume.assumeNotNull
import org.junit.Before
import org.junit.Test
import java.net.InetAddress
import java.util.concurrent.CopyOnWriteArrayList
import kotlin.concurrent.thread

/** The phone against the desktop's own code (tests/sync_peer.cpp). bin/android builds and passes it. */
class DesktopTest {
    private class Desktop(program: String) : AutoCloseable {
        private val process = ProcessBuilder(program).redirectError(ProcessBuilder.Redirect.INHERIT).start()
        private val commands = process.outputStream.bufferedWriter()
        private val reports = CopyOnWriteArrayList<List<String>>()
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
        assertEquals(listOf(DeviceLook(DeviceKind.LAPTOP)), phone.senders)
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
        assertEquals(listOf(DeviceLook(DeviceKind.LAPTOP, BarSide.RIGHT, "#4C8DFF")), phone.senders)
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
        assertEquals(listOf(DeviceLook(DeviceKind.LAPTOP)), phone.senders)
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
