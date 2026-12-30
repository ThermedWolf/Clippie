package io.github.thermedwolf.clippie.sync

import org.junit.After
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test
import java.net.InetAddress
import java.net.ServerSocket
import java.util.concurrent.CompletableFuture
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.TimeUnit

class DeviceSyncTest {
    private val open = mutableListOf<AutoCloseable>()

    private fun phone(name: String) = TestPhone(name).also { open += it }

    @After
    fun closeAll() = open.forEach { it.close() }

    @Test
    fun sharesOnlyAfterBothSidesAgree() {
        val (a, b) = phone("A") to phone("B")
        ask(a, b)
        assertEquals(a.state.asked!!.code, b.state.request!!.code)
        b.sync.acceptRequest(b.state.request!!.code)
        eventually("it is accepted") { a.state.asked?.isConfirming == true }
        assertTrue(a.state.yours.isEmpty() && b.state.yours.isEmpty())
        a.sync.confirmAdding()
        eventually("both are connected") { a.isConnected && b.isConnected }
        a.sync.share("from a")
        b.sync.share("from b")
        eventually("both copies arrive") { b.copies == listOf("from a") && a.copies == listOf("from b") }
    }

    @Test
    fun acceptsOnlyTheCodeOnTheScreen() {
        val (a, b) = phone("A") to phone("B")
        ask(a, b)
        b.sync.acceptRequest("000 00x")
        aMoment()
        assertEquals(false, a.state.asked?.isConfirming)
    }

    @Test
    fun restsAfterARefusal() {
        val (a, b) = phone("A") to phone("B")
        ask(a, b)
        b.sync.declineRequest(b.state.request!!.code)
        eventually("the refusal arrives") { a.state.problem?.kind == SyncProblem.Kind.DID_NOT_ACCEPT }
        a.sync.add(b.sync.id)
        eventually("the next try is refused at once") { a.state.asked == null && a.state.problem != null }
        assertNull(b.state.request)
    }

    @Test
    fun sendsWhatWasMissedAsLate() {
        val (a, b) = phone("A") to phone("B")
        pair(a, b)
        b.sync.setActive(false)
        eventually("the connection ends") { !a.isConnected }
        (1..12).forEach { a.sync.share("copy $it") }
        a.sync.setActive(false)
        b.sync.setActive(true)
        eventually("b listens") { b.sync.port != 0 }
        a.sync.setActive(true)
        a.sync.deviceFound(b.asFound())
        eventually("the last nine arrive") { b.lateCopies == (4..12).map { "copy $it" } }
        assertTrue(b.copies.isEmpty())
    }

    @Test
    fun remembersDevicesAndFindsThemAgain() {
        val (a, b) = phone("A") to phone("B")
        b.sync.setLook(BarSide.LEFT, "#E85D9E")
        pair(a, b)
        eventually("a knows where the handle is") { a.state.yours.single().look == DeviceLook(DeviceKind.PHONE, BarSide.LEFT, "#E85D9E") }
        a.restart()
        assertEquals("B", a.state.yours.single().name)
        assertEquals(DeviceLook(DeviceKind.PHONE, BarSide.LEFT, "#E85D9E"), a.state.yours.single().look)
        assertEquals(DeviceKind.PHONE, a.state.yours.single().look.kind)
        a.sync.deviceFound(b.asFound())
        eventually("both are connected") { a.isConnected && b.isConnected }
        b.sync.share("hello again")
        eventually("the copy arrives") { a.copies == listOf("hello again") }
    }

    @Test
    fun keepsWorkingWhenItCannotSave() {
        val a = phone("A")
        val b = phone("B")
        a.blockSaving()
        pair(a, b)
        assertEquals(SyncProblem.Kind.NOT_SAVED, a.state.problem?.kind)
        b.sync.share("still arrives")
        eventually("the copy arrives") { a.copies.contains("still arrives") }

        a.allowSaving()
        a.sync.lookAround()
        eventually("it saves by itself") { a.state.problem == null }
        a.restart()
        assertEquals(b.sync.id, a.state.yours.single().id)
    }

    @Test
    fun staysOffTheNetworkWithoutAKey() {
        val broken = TestPhone("Broken", identity = null).also { open += it }
        val other = phone("Other")
        broken.sync.deviceFound(other.asFound())
        broken.sync.search()
        broken.sync.add(other.sync.id)
        broken.sync.share("nowhere to go")
        aMoment()
        assertEquals(SyncProblem.Kind.NO_KEY, broken.state.problem?.kind)
        assertEquals(0, broken.sync.port)
        assertNull(broken.state.asked)
    }

    @Test
    fun turnsSyncOffInBothDirections() {
        val (a, b) = phone("A") to phone("B")
        pair(a, b)
        a.sync.setSync(b.sync.id, false)
        eventually("b knows") { b.state.yours.single().status == DeviceStatus.TURNED_OFF_THERE }
        a.sync.share("one")
        b.sync.share("two")
        aMoment()
        assertTrue(a.copies.isEmpty() && b.copies.isEmpty())
    }

    @Test
    fun removesOnBothSides() {
        val (a, b) = phone("A") to phone("B")
        pair(a, b)
        a.sync.remove(b.sync.id)
        eventually("both forgot") { a.state.yours.isEmpty() && b.state.yours.isEmpty() }
    }

    @Test
    fun sendsPrivateCopiesOnlyWhereAllowed() {
        val (a, b) = phone("A") to phone("B")
        pair(a, b)
        a.sync.sharePrivate("secret")
        eventually("the password arrives") { b.privateCopies == listOf("secret") }
        a.sync.setSharesPrivate(b.sync.id, false)
        a.sync.sharePrivate("another")
        aMoment()
        assertEquals(listOf("secret"), b.privateCopies)
        assertTrue(b.copies.isEmpty() && b.lateCopies.isEmpty())
    }

    // Speaks the protocol by hand, to do what a real Clippie never would.
    private inner class Attacker(
        private val identity: DeviceIdentity = newIdentity(),
        private val act: Attacker.(Message) -> Unit,
    ) : PeerConnection.Listener {
        private val loop = SyncLoop().also { open += AutoCloseable { it.close() } }
        val heard = CopyOnWriteArrayList<String>()
        val hello = CompletableFuture<Message>()
        @Volatile var isClosed = false
        lateinit var connection: PeerConnection

        fun call(victim: TestPhone) = apply {
            val address = InetAddress.getLoopbackAddress()
            loop.runAndWait { connection = PeerConnection.connect(identity, loop, this, address, victim.sync.port) }
        }

        override fun secured(connection: PeerConnection) = connection.send(
            messageOf(Type.HELLO, null, Field.VERSION to 1L, Field.NAME to "Desktop", Field.KNOWN to true),
        )

        override fun received(connection: PeerConnection, message: Message) {
            heard += message.type.orEmpty()
            if (message.type == Type.HELLO)
                hello.complete(message)
            act(message)
        }

        override fun closed(connection: PeerConnection) {
            isClosed = true
        }
    }

    @Test
    fun ignoresAStrangerWhoClaimsToBeKnown() {
        val victim = phone("Victim")
        val attacker = Attacker { message ->
            if (message.type == Type.HELLO)
                connection.send(messageOf(Type.COPY, "rm -rf ~", Field.SEQUENCE to 1L, Field.LATE to false))
        }.call(victim)
        eventually("it is cut off") { attacker.isClosed }
        assertTrue(victim.copies.isEmpty() && victim.state.yours.isEmpty())
    }

    @Test
    fun refusesANumberThatDoesNotMatchItsCommitment() {
        val victim = phone("Victim")
        val attacker = Attacker { message ->
            when (message.type) {
                Type.HELLO -> connection.send(messageOf(Type.COMMIT, PairingCode.commitment(ByteArray(32))))
                Type.NUMBER -> connection.send(messageOf(Type.REVEAL, ByteArray(32) { 1 }))
            }
        }.call(victim)
        eventually("it is cut off") { attacker.isClosed }
        assertNull(victim.state.request)
        assertTrue(Type.NUMBER in attacker.heard)
    }

    @Test
    fun doesNotLetAStrangerAcceptItself() {
        val victim = phone("Victim")
        val number = ByteArray(32) { 7 }
        val attacker = Attacker { message ->
            when (message.type) {
                Type.HELLO -> connection.send(messageOf(Type.COMMIT, PairingCode.commitment(number)))
                Type.NUMBER -> {
                    connection.send(messageOf(Type.REVEAL, number))
                    connection.send(messageOf(Type.ACCEPT))
                }
            }
        }.call(victim)
        eventually("it is cut off") { attacker.isClosed }
        assertTrue(victim.state.yours.isEmpty())
    }

    @Test
    fun tellsStrangersItsNameOnlyWhileItMayBeFound() {
        val (victim, own) = phone("Victim") to phone("Own")
        assertEquals("Victim", helloTo(victim)[Field.NAME])
        pair(victim, own) // Keeps it on the network.
        victim.sync.setDiscoverable(false)
        assertEquals(setOf(Field.TYPE, Field.VERSION, Field.KNOWN), helloTo(victim).keys)
    }

    private fun helloTo(victim: TestPhone) = Attacker {}.call(victim).hello.get(5, TimeUnit.SECONDS)

    @Test
    fun aHiddenPhoneCanStillAdd() {
        val (a, b) = phone("A") to phone("B")
        a.sync.setDiscoverable(false)
        a.sync.search() // As its devices page does.
        ask(a, b)
        assertEquals("A", b.state.request!!.name)
    }

    @Test
    fun aSilentStrangerDoesNotKeepOthersFromAsking() {
        val victim = phone("Victim")
        val attacker = Attacker { message ->
            if (message.type == Type.HELLO)
                connection.send(messageOf(Type.COMMIT, PairingCode.commitment(ByteArray(32))))
        }.call(victim)
        eventually("it is answered") { Type.NUMBER in attacker.heard }
        eventually("it is cut off") { attacker.isClosed }
    }

    @Test
    fun aFakePacketDoesNotKeepADeviceAway() {
        val (a, b) = phone("A") to phone("B")
        pair(a, b)
        b.sync.setActive(false)
        eventually("the connection ends") { !a.isConnected }
        a.restart() // On another port, so b cannot find it by itself.
        b.sync.setActive(true)
        eventually("b listens") { b.sync.port != 0 }
        ServerSocket(0, 9, InetAddress.getLoopbackAddress()).use { silent ->
            eventually("a calls the silent server") {
                a.sync.deviceFound(b.asFound().copy(port = silent.localPort))
                silent.soTimeout = 100
                runCatching { silent.accept() }.isSuccess
            }
            assertEquals(false, a.isConnected)
            eventually("the real one gets through", limitMs = 5_000) {
                a.sync.deviceFound(b.asFound())
                a.isConnected
            }
        }
    }

    @Test
    fun aCopyOnItsWayIsNotSentAgainOnceSyncIsOff() {
        val phone = phone("Phone")
        val identity = newIdentity()
        val number = ByteArray(32) { 7 }
        // Becomes one of the phone's devices, and never confirms a copy.
        val device = Attacker(identity) { message ->
            when (message.type) {
                Type.HELLO -> connection.send(messageOf(Type.COMMIT, PairingCode.commitment(number)))
                Type.NUMBER -> connection.send(messageOf(Type.REVEAL, number))
                Type.ACCEPT -> {
                    connection.send(messageOf(Type.ACCEPT))
                    connection.send(messageOf(Type.SYNC, true))
                }
            }
        }.call(phone)
        eventually("the question appears") { phone.state.request != null }
        phone.sync.acceptRequest(phone.state.request!!.code)
        eventually("it is connected") { phone.isConnected }
        phone.sync.share("one")
        eventually("the copy arrives") { Type.COPY in device.heard }
        phone.sync.setSync(phone.state.yours.single().id, false)
        device.connection.abort()
        eventually("the connection ends") { !phone.isConnected && phone.state.yours.single().status == DeviceStatus.NOT_CONNECTED }

        val again = Attacker(identity) { message ->
            if (message.type == Type.SYNC)
                connection.send(messageOf(Type.SYNC, true))
        }.call(phone)
        eventually("it is back") { Type.SYNC in again.heard }
        aMoment()
        assertTrue(Type.COPY !in again.heard)
    }

    /** Also when the other side does not stop by itself. */
    @Test
    fun turningADeviceOffDropsFilesThatAreArriving() {
        val phone = phone("Phone")
        val number = ByteArray(32) { 7 }
        val files = listOf(mapOf(Field.NAME to "a", Field.SIZE to 5L))
        val device = Attacker { message ->
            when (message.type) {
                Type.HELLO -> connection.send(messageOf(Type.COMMIT, PairingCode.commitment(number)))
                Type.NUMBER -> connection.send(messageOf(Type.REVEAL, number))
                Type.ACCEPT -> {
                    connection.send(messageOf(Type.ACCEPT))
                    connection.send(messageOf(Type.SYNC, true))
                    connection.send(messageOf(
                        Type.LARGE, null, Field.SEQUENCE to 1L, Field.KIND to LargeKind.FILES, Field.SIZE to 5L, Field.FILES to files,
                    ))
                }
            }
        }.call(phone)
        eventually("the question appears") { phone.state.request != null }
        phone.sync.acceptRequest(phone.state.request!!.code)
        eventually("the files are arriving") { Type.NEXT in device.heard }
        assertEquals(1, phone.receivedFolder.list()!!.size)
        phone.sync.setSync(phone.state.yours.single().id, false)
        eventually("nothing is left of them") { phone.receivedFolder.list()!!.isEmpty() }
        device.connection.send(messageOf(Type.PART, ByteArray(5), Field.SEQUENCE to 1L))
        aMoment()
        assertTrue(phone.receivedFolder.list()!!.isEmpty() && phone.files.isEmpty())
    }

    @Test
    fun cutsOffAStrangerWhoSendsTooMuch() {
        val victim = phone("Victim")
        val attacker = Attacker { message ->
            if (message.type == Type.HELLO)
                connection.send(messageOf(Type.COMMIT, "x".repeat(5000)))
        }.call(victim)
        eventually("it is cut off") { attacker.isClosed }
    }
}
