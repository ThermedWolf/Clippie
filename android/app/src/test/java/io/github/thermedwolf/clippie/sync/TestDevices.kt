package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.OutgoingFiles
import io.github.thermedwolf.clippie.copies.PngFile
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import org.json.JSONObject
import org.junit.Assert.fail
import java.io.File
import java.net.InetAddress
import java.nio.file.Files
import java.security.KeyStore
import java.security.PrivateKey
import java.security.cert.X509Certificate
import java.util.concurrent.CopyOnWriteArrayList
import java.util.concurrent.CountDownLatch
import java.util.concurrent.atomic.AtomicInteger

/** Waits for something another thread does. */
fun eventually(what: String, limitMs: Long = 8_000, check: () -> Boolean) {
    val end = System.nanoTime() + limitMs * 1_000_000
    while (!check()) {
        if (System.nanoTime() > end)
            fail("Did not happen: $what")
        Thread.sleep(10)
    }
}

/** Long enough for something that must not happen to happen anyway. */
fun aMoment() = Thread.sleep(400)

/** Android makes this key in its keystore; here the JDK's own tool does. */
fun newIdentity(): DeviceIdentity {
    val folder = Files.createTempDirectory("clippie-key").toFile()
    try {
        val file = File(folder, "key.p12")
        val made = ProcessBuilder(
            File(System.getProperty("java.home"), "bin/keytool").path, "-genkeypair", "-alias", "device",
            "-keyalg", "EC", "-groupname", "secp256r1", "-dname", "CN=Clippie", "-validity", "36500",
            "-storetype", "PKCS12", "-storepass", PASSWORD, "-keystore", file.path,
        ).redirectErrorStream(true).start()
        val output = made.inputStream.bufferedReader().readText()
        check(made.waitFor() == 0) { output }
        val store = KeyStore.getInstance("PKCS12").apply { file.inputStream().use { load(it, PASSWORD.toCharArray()) } }
        return DeviceIdentity(
            store.getKey("device", PASSWORD.toCharArray()) as PrivateKey,
            store.getCertificate("device") as X509Certificate,
        )
    } finally {
        folder.deleteRecursively()
    }
}

private const val PASSWORD = "only-for-this-test"

/** A phone on this computer. Only finding each other is done by hand. */
class TestPhone(private val name: String, private val identity: DeviceIdentity? = newIdentity()) : DeviceSync.Receiver, AutoCloseable {
    private val folder = Files.createTempDirectory("clippie-phone").toFile()
    val copies = CopyOnWriteArrayList<String>()
    val lateCopies = CopyOnWriteArrayList<String>()
    val privateCopies = CopyOnWriteArrayList<String>()
    val images = CopyOnWriteArrayList<ByteArray>()
    val lateImages = CopyOnWriteArrayList<ByteArray>()
    val files = CopyOnWriteArrayList<List<File>>()
    val lateFiles = CopyOnWriteArrayList<List<File>>()
    val filesNotSent = AtomicInteger()
    /** Set to hold up the check of the next images. */
    var checkGate = CountDownLatch(0)
    val receivedFolder get() = File(folder, "received")
    /** What each of those copies came from. */
    val senders = CopyOnWriteArrayList<CopySender>()
    val missedByFriends = CopyOnWriteArrayList<String>()
    var sync = start()
        private set

    val state get() = sync.state.value
    val isConnected get() = state.yours.singleOrNull()?.status == DeviceStatus.CONNECTED
    val hasFriend get() = state.friends.singleOrNull()?.isConnected == true

    private fun start() = DeviceSync(
        identity, DeviceStorage(File(folder, "devices.json")),
        DeviceSync.Options(
            name, ReceivedFiles(receivedFolder, ReceivedFiles.Limits(spareBytes = 0)), ::check, port = 0, findDevices = false,
        ), this,
    ).also {
        it.setDiscoverable(true)
        it.setActive(true)
        if (identity != null)
            eventually("$name listens") { it.port != 0 }
    }

    // Without decoding, which only Android can.
    private fun check(png: ByteArray): ClipImage? {
        checkGate.await()
        return PngFile.check(png)?.let { ClipImage(it.bytes, it.bytes, it.width, it.height) }
    }

    /** Files to send, in a folder that disappears after that. */
    fun outgoing(vararg contents: Pair<String, ByteArray>): OutgoingFiles {
        val place = Files.createTempDirectory(folder.toPath(), "outgoing").toFile()
        return OutgoingFiles(place, contents.map { (name, content) -> File(place, name).apply { writeBytes(content) } })
    }

    val outgoingFolders get() = folder.listFiles { file -> file.name.startsWith("outgoing") }!!.size

    fun restart() {
        sync.close()
        sync = start()
    }

    /** As when the phone is full: a folder is in the way of the new file. */
    fun blockSaving() = check(File(folder, "devices.json.new").mkdir())
    fun allowSaving() = check(File(folder, "devices.json.new").delete())

    fun asFound() = FoundDevice(sync.id, name, sync.port, InetAddress.getLoopbackAddress(), DeviceLook(DeviceKind.PHONE))

    override fun copyReceived(text: String, late: Boolean, from: CopySender) {
        senders += from
        (if (late) lateCopies else copies) += text
    }

    override fun privateCopyReceived(text: String, from: CopySender) {
        senders += from
        privateCopies += text
    }

    override fun imageReceived(image: ClipImage, late: Boolean, from: CopySender) {
        senders += from
        (if (late) lateImages else images) += image.png
    }

    override fun filesReceived(files: List<File>, late: Boolean, from: CopySender) {
        senders += from
        (if (late) lateFiles else this.files) += files
    }

    override fun filesNotSent() {
        filesNotSent.incrementAndGet()
    }

    override fun friendMissedCopy(name: String) {
        missedByFriends += name
    }

    /** A saved file of a Clippie from before friends' devices reads only the names without this. */
    val savedKeys get() = JSONObject(File(folder, "devices.json").readText()).keys().asSequence().toList()

    override fun close() {
        sync.close()
        folder.deleteRecursively()
    }
}

fun ask(from: TestPhone, to: TestPhone, isFriend: Boolean = false) {
    from.sync.deviceFound(to.asFound())
    from.sync.add(to.sync.id, isFriend)
    eventually("the question appears") { to.state.request != null && from.state.asked?.code?.isNotEmpty() == true }
}

fun pair(from: TestPhone, to: TestPhone, isFriend: Boolean = false) {
    ask(from, to, isFriend)
    to.sync.acceptRequest(to.state.request!!.code)
    eventually("it is accepted") { from.state.asked?.isConfirming == true }
    from.sync.confirmAdding()
    eventually("both are connected") { if (isFriend) from.hasFriend && to.hasFriend else from.isConnected && to.isConnected }
}
