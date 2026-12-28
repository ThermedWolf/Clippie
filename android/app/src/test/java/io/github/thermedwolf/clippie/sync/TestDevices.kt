package io.github.thermedwolf.clippie.sync

import org.junit.Assert.fail
import java.io.File
import java.net.InetAddress
import java.nio.file.Files
import java.security.KeyStore
import java.security.PrivateKey
import java.security.cert.X509Certificate
import java.util.concurrent.CopyOnWriteArrayList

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
    /** What each of those copies came from. */
    val senders = CopyOnWriteArrayList<DeviceLook>()
    var sync = start()
        private set

    val state get() = sync.state.value
    val isConnected get() = state.yours.singleOrNull()?.status == DeviceStatus.CONNECTED

    private fun start() = DeviceSync(
        identity, DeviceStorage(File(folder, "devices.json")),
        DeviceSync.Options(name, port = 0, findDevices = false), this,
    ).also {
        it.setDiscoverable(true)
        it.setActive(true)
        if (identity != null)
            eventually("$name listens") { it.port != 0 }
    }

    fun restart() {
        sync.close()
        sync = start()
    }

    /** As when the phone is full: a folder is in the way of the new file. */
    fun blockSaving() = check(File(folder, "devices.json.new").mkdir())
    fun allowSaving() = check(File(folder, "devices.json.new").delete())

    fun asFound() = FoundDevice(sync.id, name, sync.port, InetAddress.getLoopbackAddress(), DeviceLook(DeviceKind.PHONE))

    override fun copyReceived(text: String, late: Boolean, from: DeviceLook) {
        senders += from
        (if (late) lateCopies else copies) += text
    }

    override fun privateCopyReceived(text: String, from: DeviceLook) {
        senders += from
        privateCopies += text
    }

    override fun close() {
        sync.close()
        folder.deleteRecursively()
    }
}

fun ask(from: TestPhone, to: TestPhone) {
    from.sync.deviceFound(to.asFound())
    from.sync.add(to.sync.id)
    eventually("the question appears") { to.state.request != null && from.state.asked?.code?.isNotEmpty() == true }
}

fun pair(from: TestPhone, to: TestPhone) {
    ask(from, to)
    to.sync.acceptRequest(to.state.request!!.code)
    eventually("it is accepted") { from.state.asked?.isConfirming == true }
    from.sync.confirmAdding()
    eventually("both are connected") { from.isConnected && to.isConnected }
}
