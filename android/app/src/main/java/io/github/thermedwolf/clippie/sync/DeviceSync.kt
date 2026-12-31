package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.OutgoingFiles
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import io.github.thermedwolf.clippie.normalizedColor
import java.io.File
import java.io.IOException
import java.net.InetSocketAddress
import java.net.ServerSocket
import java.net.Socket
import java.util.concurrent.Executors
import kotlin.concurrent.thread
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/**
 * Shares copies between the user's own devices, directly and encrypted, and sends single
 * ones to the device of a friend. It speaks
 * the same protocol as the desktop's device_sync.cpp, which explains it further.
 * Everything that is private here runs on the loop.
 */
class DeviceSync(
    /** Without one, this device stays off the network. */
    private val identity: DeviceIdentity?,
    private val storage: DeviceStorage,
    private val options: Options,
    private val receiver: Receiver,
) {
    class Options(
        /** How this device is called on the others. */
        val name: String,
        val receivedFiles: ReceivedFiles,
        /** Decodes a PNG from another device. Null when it is damaged or too large. */
        val checkImage: (ByteArray) -> ClipImage?,
        val port: Int = DeviceFinder.PORT,
        /** Tests connect devices themselves. */
        val findDevices: Boolean = true,
    )

    /** Called on the loop. */
    interface Receiver {
        /** [late] copies were made while this device was away. */
        fun copyReceived(text: String, late: Boolean, from: CopySender)
        /** Never to be saved. */
        fun privateCopyReceived(text: String, from: CopySender)
        /** A [late] one was made while this device was away, or before something newer was copied. */
        fun imageReceived(image: ClipImage, late: Boolean, from: CopySender)
        fun filesReceived(files: List<File>, late: Boolean, from: CopySender)
        fun filesNotSent()
        /** Something for a friend's device that will not go again. */
        fun friendMissedCopy(name: String)
    }

    val id = identity?.id.orEmpty()
    private val ownName = DeviceFinder.cleanName(options.name)
    private val loop = SyncLoop()
    private val finder = DeviceFinder(loop, ::handleFound)
    private val pairing = Pairing(loop, id, PairingOwner())
    private val devices = sortedMapOf<String, YourDeviceLink>()
    private val nearby = mutableMapOf<String, FoundDevice>()
    private val strangers = mutableListOf<PeerConnection>()
    private val strangerNames = mutableMapOf<PeerConnection, String>()
    /** Removed by the user; nothing they still say counts. */
    private val leaving = mutableSetOf<PeerConnection>()
    private val privateOffers = PrivateOffers(loop) { id -> devices[id]?.let { receiver.friendMissedCopy(it.name) } }
    /** One at a time: in the order they arrived, and never several in memory at once. */
    private val imageChecks = Executors.newSingleThreadExecutor { work -> Thread(work, "clippie-images").apply { isDaemon = true } }
    /** The images that are being checked, and which device they came from. */
    private val checking = mutableListOf<Pair<YourDeviceLink, LargeCopyReceiver.Moment>>()

    private var server: ServerSocket? = null
    private var isActive = false
    private var isDiscoverable = false
    private var ownLook = DeviceLook(OWN_KIND)
    private var searching: SyncLoop.Timer? = null
    private var problem: SyncProblem? = null
    private var isUnsaved = false
    private var lastSequence = 0L

    private val shown = MutableStateFlow(SyncState())
    val state: StateFlow<SyncState> = shown.asStateFlow()

    /** Where the others reach this device; 0 while it is not listening. */
    val port get() = server?.localPort ?: 0

    init {
        loop.runAndWait {
            for (saved in storage.load()) {
                devices[saved.id] = newLink(saved.id, saved.name, saved.isFriend).apply {
                    look = saved.look
                    sync = saved.sync
                    sharesPrivate = saved.sharesPrivate
                    takes = saved.takes
                    address = saved.address
                    port = saved.port
                }
            }
            updateState()
        }
    }

    // --- What the app asks for

    /** Whether the network may be used at all. Copies made in the meantime wait. */
    fun setActive(active: Boolean) = loop.run {
        saveAgain()
        if (isActive == active || identity == null)
            return@run
        isActive = active
        if (!active) {
            pairing.stop()
            stopSearching()
            devices.values.forEach { it.retry?.cancel() }
            openConnections().forEach { it.finish() }
        }
        updateNetwork()
        if (active)
            connectAll()
    }

    /** Whether devices that are not the user's can see this one. */
    fun setDiscoverable(discoverable: Boolean) = loop.run {
        if (isDiscoverable != discoverable) {
            isDiscoverable = discoverable
            updateNetwork()
        }
    }

    /** Where this phone has its edge handle and in which color ("#RRGGBB"), for its picture on the others. */
    fun setLook(barSide: BarSide, accent: String) = loop.run {
        val look = DeviceLook(OWN_KIND, barSide, accent)
        if (ownLook == look)
            return@run
        ownLook = look
        finder.look = look
        devices.values.forEach { device -> device.connection?.let(::sendLook) }
    }

    private fun sendLook(connection: PeerConnection) {
        connection.send(messageOf(Type.BAR, ownLook.barSide.savedName))
        connection.send(messageOf(Type.COLOR, ownLook.accent))
    }

    /** After a change of network, or when the phone wakes up. */
    fun lookAround() = loop.run {
        saveAgain()
        if (isActive && devices.values.any { it.connection == null }) {
            finder.callOut()
            connectAll()
        }
    }

    fun search() = loop.run {
        if (!isActive)
            return@run
        // The one being added stays, or it could no longer be confirmed.
        nearby.keys.retainAll { it == pairing.asked?.id }
        searching?.cancel()
        searching = loop.after(SEARCH_MS) {
            stopSearching()
            updateNetwork()
        }
        updateNetwork()
        finder.callOut()
        updateState()
    }

    /** Sends a copy to every device that syncs, now or once it is back. */
    fun share(text: String) = loop.run {
        privateOffers.forgetOwn() // It would arrive after this newer copy and replace it.
        overtake()
        devices.values.filter { it.syncs }.forEach { sendOrKeep(it, text) }
    }

    private fun sendOrKeep(device: YourDeviceLink, text: String) {
        if (device.connection != null) {
            sendCopy(device, text, late = false)
        } else {
            device.keepWaiting(text)
            connectAgain(device)
        }
    }

    /** As a text, to every device that takes images. */
    fun shareImage(png: ByteArray) = loop.run {
        privateOffers.forgetOwn()
        for (device in devices.values.filter { it.mayTake(LargeKind.IMAGE) }) {
            device.sender.addImage(png)
            connectAgain(device)
        }
    }

    /** Only to devices that are there, or that answer within a moment. */
    fun shareFiles(files: OutgoingFiles) = loop.run {
        privateOffers.forgetOwn()
        files.keep()
        for (device in devices.values.filter { it.mayTake(LargeKind.FILES) }) {
            device.sender.addFiles(files)
            connectAgain(device)
            limitFilesWait(device)
        }
        files.release()
        updateState()
    }

    private fun connectAgain(device: YourDeviceLink) {
        device.retries = 0
        connect(device)
    }

    private fun limitFilesWait(device: YourDeviceLink) {
        if (!device.toldSync && device.sender.hasFiles)
            loop.after(FILES_WAIT_MS) {
                if (!device.toldSync)
                    device.sender.dropWaitingFiles()
                updateState()
            }
    }

    /** After the user turned that off. */
    fun forgetFiles() = loop.run { devices.values.filterNot { it.isFriend }.forEach { it.sender.forgetFiles() } }

    /**
     * Something was copied on this phone, so nothing older may replace it, here or elsewhere:
     * what is still arriving, and what still waits to be sent.
     */
    fun copiedHere() = loop.run { overtake() }

    private fun overtake(except: YourDeviceLink? = null) {
        devices.values.filter { it !== except }.forEach { it.receiver.overtake() }
        checking.filter { it.first !== except }.forEach { it.second.isLate = true }
        devices.values.filterNot { it.isFriend }.forEach { it.sender.overtake() } // A friend never gets that newer copy.
    }

    /** Offers a password to the devices that may have it. Only those that answer at once get it. */
    fun sharePrivate(text: String) = loop.run {
        overtake()
        val sequence = ++lastSequence
        privateOffers.make(text, sequence)
        for (device in devices.values.filter { it.mayHavePrivate })
            device.connection?.send(messageOf(Type.OFFER, null, Field.SEQUENCE to sequence))
    }

    /** After the user turned that off. */
    fun forgetPrivateCopy() = loop.run { privateOffers.forgetOwn() }

    // --- For the device of one friend

    private fun friend(id: String) = devices[id]?.takeIf { it.isFriend }

    /** Waits when it is away, as [sendImageTo] does. */
    fun sendTo(id: String, text: String) = loop.run {
        val device = friend(id)?.takeIf { isUsable(text) } ?: return@run
        device.sender.overtake()
        sendOrKeep(device, text)
    }

    fun sendImageTo(id: String, png: ByteArray) = loop.run {
        val device = friend(id) ?: return@run
        device.sender.addImage(png)
        connectAgain(device)
    }

    fun sendFilesTo(id: String, files: OutgoingFiles) = loop.run {
        files.keep()
        friend(id)?.let { device ->
            if (device.isConnected && LargeKind.FILES in device.takes)
                device.sender.addFiles(files)
            else
                receiver.friendMissedCopy(device.name)
        }
        files.release()
        updateState()
    }

    fun sendPrivateTo(id: String, text: String) = loop.run {
        val device = friend(id)?.takeIf { isUsable(text) } ?: return@run
        device.sender.overtake()
        val connection = device.connection ?: return@run receiver.friendMissedCopy(device.name)
        val sequence = ++lastSequence
        privateOffers.make(text, sequence, id)
        connection.send(messageOf(Type.OFFER, null, Field.SEQUENCE to sequence))
    }

    /** After clearing the history: those copies must not turn up elsewhere. */
    fun forgetWaitingCopies() = loop.run {
        for (device in devices.values) {
            device.forgetCopies()
            device.sender.forgetImages()
        }
    }

    /** As one of the user's own, which gets every copy, or as that of a friend. */
    fun add(id: String, isFriend: Boolean = false) = loop.run {
        val found = nearby[id] ?: return@run
        val address = found.address ?: return@run
        val identity = identity ?: return@run
        if (pairing.asked != null)
            return@run
        problem = null
        pairing.ask(found, isFriend) { newStranger { PeerConnection.connect(identity, loop, it, address, found.port) } }
    }

    fun confirmAdding() = loop.run { pairing.confirm() }
    fun cancelAdding() = loop.run { pairing.cancelAsking() }
    fun acceptRequest(code: String) = loop.run { pairing.accept(code) }
    fun declineRequest(code: String) = loop.run { pairing.decline(code) }

    fun setSync(id: String, sync: Boolean) = loop.run {
        val device = devices[id]?.takeIf { !it.isFriend && it.sync != sync } ?: return@run
        device.sync = sync
        device.forgetCopies() // Also those on their way, or they would go again after a lost connection.
        device.sender.forget()
        device.receiver.forget()
        device.connection?.send(messageOf(Type.SYNC, sync))
        save()
        updateState()
    }

    fun setSharesPrivate(id: String, shares: Boolean) = loop.run {
        val device = devices[id]?.takeIf { !it.isFriend } ?: return@run
        device.sharesPrivate = shares
        save()
        updateState()
    }

    fun remove(id: String) = loop.run {
        val device = devices[id] ?: return@run
        device.connection?.let(::sayGoodbye)
        device.connection = null
        forget(device)
        finder.callOut() // It may be listed as nearby again.
    }

    fun deviceFound(device: FoundDevice) = loop.run { handleFound(device) }

    fun close() {
        loop.runAndWait {
            isActive = false
            updateNetwork()
            openConnections().forEach { it.abort() }
        }
        loop.close()
        imageChecks.shutdown()
    }

    // --- The network

    // Without being discoverable and without any device, nothing touches the network.
    private fun updateNetwork() {
        finder.name = if (isDiscoverable) ownName else ""
        if (!isActive || (!isDiscoverable && devices.isEmpty() && searching == null)) {
            finder.stop()
            closeServer()
            return
        }
        if (server != null)
            return
        val opened = openServer(options.port) ?: openServer(0)
        if (opened == null) {
            problem = SyncProblem(SyncProblem.Kind.NO_NETWORK)
            updateState()
            return
        }
        server = opened
        thread(name = "clippie-server", isDaemon = true) { takeConnections(opened) }
        if (options.findDevices) {
            finder.start(id, opened.localPort)
            finder.callOut()
        }
    }

    private fun openServer(port: Int): ServerSocket? {
        val opened = ServerSocket()
        return try {
            opened.reuseAddress = true
            opened.bind(InetSocketAddress(DeviceFinder.ANY_ADDRESS, port))
            opened
        } catch (_: IOException) {
            opened.close()
            null
        }
    }

    private fun closeServer() {
        server?.close()
        server = null
    }

    private fun takeConnections(server: ServerSocket) {
        while (true) {
            val socket = try {
                server.accept()
            } catch (_: IOException) {
                if (server.isClosed)
                    return
                continue
            }
            if (!loop.runAndWait { takeConnection(socket) }) {
                socket.close()
                return
            }
        }
    }

    private fun takeConnection(socket: Socket) {
        val identity = identity ?: return socket.close()
        val address = socket.inetAddress
        val fromSameAddress = strangers.count { !it.isOutgoing && it.address == address }
        val isWelcome = isActive && address != null && LocalNetwork.contains(address)
            && strangers.size < MOST_STRANGERS && fromSameAddress < MOST_FROM_ONE_ADDRESS
        if (isWelcome)
            newStranger { PeerConnection.accept(identity, loop, it, socket) }
        else
            socket.close()
    }

    /** Everyone is a stranger until hello shows that it is one of the user's devices. */
    private fun newStranger(open: (PeerConnection.Listener) -> PeerConnection): PeerConnection {
        val connection = open(Conversation())
        strangers += connection
        loop.after(STRANGER_LIMIT_MS) {
            if (connection in strangers && !pairing.uses(connection))
                connection.abort()
        }
        return connection
    }

    private fun openConnections() =
        (strangers + leaving + devices.values.flatMap { listOfNotNull(it.connection, it.attempt) }).distinct()

    // Anyone on the network can send these, so nothing here is saved or trusted.
    private fun handleFound(found: FoundDevice) {
        val address = found.address ?: return
        if (!isActive || !LocalNetwork.contains(address))
            return
        val device = devices[found.id]
        if (device != null) {
            if (device.connection == null) {
                dropStuckAttempt(device, found)
                device.address = address
                device.port = found.port
                device.retries = 0
                connect(device)
            }
            return
        }
        if (found.id == pairing.asked?.id)
            return
        if (found.name.isEmpty())
            nearby.remove(found.id)
        else if (found.id in nearby || nearby.size < MOST_NEARBY)
            nearby[found.id] = found
        updateState()
    }

    private inner class Conversation : PeerConnection.Listener {
        override fun secured(connection: PeerConnection) {
            val peer = connection.peerId
            val isWrongDevice = pairing.isWrongDevice(connection)
                || devices.values.any { it.attempt === connection && it.id != peer }
            if (!isActive || isWrongDevice || peer == id) {
                connection.abort()
                return
            }
            val hello = messageOf(Type.HELLO, null, Field.VERSION to PROTOCOL_VERSION, Field.KNOWN to (peer in devices), Field.FRIENDS to true)
            val about = mapOf(Field.NAME to ownName, Field.KIND to OWN_KIND.savedName)
            connection.send(if (mayKnowOurName(connection)) hello + about else hello)
        }

        /**
         * A device that does not want to be listed tells strangers nothing about itself,
         * unless the user is adding that one.
         */
        private fun mayKnowOurName(connection: PeerConnection) =
            isDiscoverable || connection.peerId in devices || pairing.uses(connection)

        override fun received(connection: PeerConnection, message: Message) {
            if (connection in leaving)
                return
            val device = devices[connection.peerId]
            when {
                message.type == Type.HELLO -> handleHello(connection, message)
                device != null && device.connection === connection -> handleFromDevice(device, connection, message)
                else -> pairing.handle(connection, message, strangerNames[connection].orEmpty().takeIf { isDiscoverable }.orEmpty())
            }
        }

        override fun closed(connection: PeerConnection) = connectionClosed(connection)
    }

    private fun handleHello(connection: PeerConnection, message: Message) {
        if (message[Field.VERSION] != PROTOCOL_VERSION) {
            connection.abort()
            return
        }
        val name = DeviceFinder.cleanName(message[Field.NAME] as? String ?: "")
        connection.kind = DeviceKind.fromName(message[Field.KIND] as? String)
        val device = devices[connection.peerId]
        if (device != null && message[Field.KNOWN] == true) {
            if (name.isNotEmpty())
                device.name = name
            device.look = device.look.copy(kind = connection.kind)
            adopt(device, connection)
            return
        }
        // It removed us while we were away. Its key proves that this is really it.
        if (device != null)
            forget(device)
        if (pairing.uses(connection))
            pairing.commitTo(connection, knowsFriends = message[Field.FRIENDS] == true)
        else
            strangerNames[connection] = name
    }

    private fun connectionClosed(connection: PeerConnection) {
        strangers -= connection
        strangerNames -= connection
        leaving -= connection
        for (device in devices.values) {
            when {
                device.attempt === connection -> device.attempt = null
                device.connection === connection -> device.connection = null
                else -> continue
            }
            if (device.connection == null) {
                device.connectionLost()
                limitFilesWait(device)
                planRetry(device)
            }
        }
        pairing.connectionClosed(connection)
        updateState()
    }

    /**
     * The other side closes once it has read this. Closing here could drop the
     * message, when a copy from there is still on its way.
     */
    private fun sayGoodbye(connection: PeerConnection) {
        leaving += connection
        connection.send(messageOf(Type.REMOVE))
        loop.after(GOODBYE_LIMIT_MS) { connection.abort() }
    }

    // --- The user's devices

    private fun connectAll() = devices.values.forEach { device ->
        device.retries = 0
        connect(device)
    }

    private fun connect(device: YourDeviceLink) {
        val address = device.address
        val identity = identity ?: return
        if (!isActive || device.connection != null || device.attempt != null || address == null || device.port == 0)
            return
        device.retry?.cancel()
        device.attempt = newStranger { PeerConnection.connect(identity, loop, it, address, device.port) }
    }

    /**
     * Packets can be faked, and one that points at a server that never answers would keep
     * the real device waiting until that attempt ends.
     */
    private fun dropStuckAttempt(device: YourDeviceLink, found: FoundDevice) {
        val attempt = device.attempt ?: return
        if (attempt.age < STUCK_MS || (attempt.address == found.address && attempt.port == found.port))
            return
        device.attempt = null // First, or closing it would plan another try.
        attempt.abort()
    }

    /** After the last one it waits until the device calls out, or until there is a new copy. */
    private fun planRetry(device: YourDeviceLink) {
        val delay = RETRY_DELAYS_MS.getOrNull(device.retries) ?: return
        if (!isActive)
            return
        device.retries++
        device.retry?.cancel()
        device.retry = loop.after(delay) { connect(device) }
    }

    // Both devices often call each other at the same moment. Both must keep the same
    // connection, so then the one started by the lowest id stays. An older one may
    // be left over from before a device lost its network, so there the new one wins.
    private fun keepsNew(current: PeerConnection, other: PeerConnection): Boolean {
        if (current.age > SAME_MOMENT_MS || current.isOutgoing == other.isOutgoing)
            return true
        return other.isOutgoing == id < other.peerId
    }

    private fun adopt(device: YourDeviceLink, connection: PeerConnection) {
        if (device.attempt === connection)
            device.attempt = null
        val current = device.connection
        if (current != null && current !== connection) {
            if (!keepsNew(current, connection)) {
                connection.finish()
                return
            }
            device.connection = connection
            device.connectionLost()
            current.finish()
        }
        device.connection = connection
        // Only now is the address known to be right. The port is that of the listening side.
        device.address = connection.address
        if (connection.isOutgoing)
            device.port = connection.port
        device.retries = 0
        device.retry?.cancel()
        strangers -= connection
        strangerNames -= connection
        connection.setTrusted()
        sendLook(connection)
        // As one text: the first versions of this app end the connection over a list.
        connection.send(messageOf(Type.TAKES, LargeKind.ALL.joinToString(" ")))
        connection.send(messageOf(Type.SYNC, device.sync))
        save()
        updateState()
    }

    private fun changeLook(device: YourDeviceLink, look: DeviceLook) {
        if (device.look == look)
            return
        device.look = look
        save()
        updateState()
    }

    private fun handleFromDevice(device: YourDeviceLink, connection: PeerConnection, message: Message) {
        when (message.type) {
            Type.SYNC -> {
                device.syncThere = message.isOn
                // Only now is it known whether it wants what was copied in the meantime.
                if (!device.syncThere)
                    device.forgetWaiting()
                device.takeWaiting().forEach { sendCopy(device, it, late = true) }
                device.toldSync = true
                readyForLargeCopies(device)
                updateState()
            }
            Type.BAR -> changeLook(device, device.look.copy(barSide = BarSide.fromName(message.text)))
            Type.COLOR -> changeLook(device, device.look.copy(accent = normalizedColor(message.text).orEmpty()))
            Type.TAKES -> {
                device.toldTakes = true
                changeTakes(device, LargeKind.setOf(message.text))
            }
            Type.LARGE -> device.receiver.announced(message, mayTake = device.sync)
            Type.PART -> if (!device.receiver.partArrived(message))
                connection.abort()
            Type.STOP -> device.receiver.stopped(message)
            Type.NEXT, Type.REFUSE -> device.sender.handle(message)
            Type.COPY -> {
                connection.send(messageOf(Type.CONFIRM, null, Field.SEQUENCE to message.sequence))
                if (!device.sync || !isUsable(message.text))
                    return
                val isLate = message[Field.LATE] == true
                if (!isLate)
                    overtake()
                receiver.copyReceived(message.text, isLate, device.asSender)
            }
            Type.CONFIRM -> {
                device.sender.handle(message)
                device.confirmed(message.sequence)
                restartConfirmLimit(device)
            }
            Type.OFFER -> if (device.sync) {
                device.wantedPassword = YourDeviceLink.WantedPassword(message.sequence, System.currentTimeMillis())
                connection.send(messageOf(Type.WANT, null, Field.SEQUENCE to message.sequence))
            }
            Type.WANT -> {
                val friendId = device.id.takeIf { device.isFriend }
                if (friendId == null && !device.mayHavePrivate)
                    return
                val text = privateOffers.textFor(message.sequence, friendId) ?: return
                connection.send(messageOf(Type.PRIVATE_COPY, text, Field.SEQUENCE to message.sequence))
                if (friendId != null)
                    privateOffers.forget(friendId)
            }
            Type.PRIVATE_COPY -> {
                // This device may have slept since it asked, and then the password is old.
                val wanted = device.wantedPassword
                device.wantedPassword = null
                val isInTime = wanted != null && wanted.sequence == message.sequence && PrivateOffers.isInTime(wanted.since)
                if (!isInTime || !device.sync || !isUsable(message.text))
                    return
                overtake()
                receiver.privateCopyReceived(message.text, device.asSender)
            }
            Type.REMOVE -> forget(device)
        }
    }

    private fun newLink(id: String, name: String, isFriend: Boolean) = YourDeviceLink(id, name, isFriend).also { device ->
        device.sender = LargeCopySender(SendingTo(device))
        device.receiver = LargeCopyReceiver(options.receivedFiles, isFromFriend = isFriend, ReceivingFrom(device))
    }

    private fun changeTakes(device: YourDeviceLink, takes: Set<String>) {
        if (device.takes == takes)
            return
        device.takes = takes
        save()
    }

    private fun readyForLargeCopies(device: YourDeviceLink) {
        // An older Clippie knows no images, also when a newer one was there before.
        if (!device.toldTakes)
            changeTakes(device, emptySet())
        if (!device.syncThere || LargeKind.IMAGE !in device.takes)
            device.sender.forgetImages()
        if (!device.syncThere || LargeKind.FILES !in device.takes)
            device.sender.forgetFiles()
        if (device.syncThere)
            device.sender.setReady()
    }

    private inner class SendingTo(private val device: YourDeviceLink) : LargeCopySender.Owner {
        override fun send(message: Message) {
            device.connection?.send(message)
        }

        override fun nextSequence() = ++lastSequence

        override fun answerChanged() {
            // The limit starts again with each answer, since a large copy takes many.
            if (!device.sender.awaitsAnswer || device.confirmLimit == null)
                restartConfirmLimit(device)
            if (shown.value.isSending != isSending())
                updateState()
        }

        override fun notSent(isImage: Boolean) = when {
            device.isFriend -> receiver.friendMissedCopy(device.name)
            isImage -> Unit // The user did not send that one on purpose.
            else -> receiver.filesNotSent()
        }
    }

    private inner class ReceivingFrom(private val device: YourDeviceLink) : LargeCopyReceiver.Owner {
        override fun send(message: Message) {
            device.connection?.send(message)
        }

        override fun imageArrived(png: ByteArray, moment: LargeCopyReceiver.Moment) {
            val check = device to moment
            checking += check
            imageChecks.execute {
                val image = options.checkImage(png)
                loop.run {
                    checking -= check
                    if (image != null && arrived(moment))
                        receiver.imageReceived(image, moment.isLate, device.asSender)
                }
            }
        }

        override fun filesArrived(files: List<File>, moment: LargeCopyReceiver.Moment) {
            if (arrived(moment))
                receiver.filesReceived(files, moment.isLate, device.asSender)
        }

        /** False when the user turned the device off or removed it in the meantime. */
        private fun arrived(moment: LargeCopyReceiver.Moment): Boolean {
            if (devices[device.id] !== device || !device.sync)
                return false
            // What comes next from the same device is newer than this.
            if (!moment.isLate)
                overtake(except = device)
            return true
        }
    }

    private fun isSending() = devices.values.any { it.sender.isBusy }

    private fun sendCopy(device: YourDeviceLink, text: String, late: Boolean) {
        val connection = device.connection ?: return device.keepWaiting(text)
        val sequence = ++lastSequence
        device.sent(sequence, text)
        connection.send(messageOf(Type.COPY, text, Field.SEQUENCE to sequence, Field.LATE to late))
        if (device.confirmLimit == null)
            restartConfirmLimit(device)
    }

    /** A connection can look alive while the other device is gone. */
    private fun restartConfirmLimit(device: YourDeviceLink) {
        device.confirmLimit?.cancel()
        device.confirmLimit = null
        if (device.hasUnconfirmed || device.sender.awaitsAnswer)
            device.confirmLimit = loop.after(CONFIRM_LIMIT_MS) { device.connection?.abort() }
    }

    private fun forget(device: YourDeviceLink) {
        devices -= device.id
        device.retry?.cancel()
        device.forgetCopies()
        device.sender.forget()
        device.receiver.forget()
        listOfNotNull(device.connection, device.attempt).filterNot(pairing::uses).forEach { it.finish() }
        save()
        updateNetwork()
        updateState()
    }

    private inner class PairingOwner : Pairing.Owner {
        override fun pairingChanged() = updateState()

        override fun paired(connection: PeerConnection, name: String, isFriend: Boolean) {
            val found = nearby.remove(connection.peerId)
            val device = newLink(connection.peerId, name, isFriend)
            device.look = DeviceLook(connection.kind)
            device.port = found?.port ?: options.port
            devices[device.id] = device
            updateNetwork()
            adopt(device, connection)
        }

        override fun pairingFailed(problem: SyncProblem) {
            this@DeviceSync.problem = problem
        }
    }

    // --- What is saved and shown

    private fun stopSearching() {
        searching?.cancel()
        searching = null
        updateState()
    }

    /** The caller shows the new state, and with it whether this worked. */
    private fun save() {
        try {
            storage.save(devices.values.map { it.toSaved() })
            isUnsaved = false
        } catch (_: IOException) {
            isUnsaved = true // Most likely, the phone is full.
        }
    }

    /** Until this works, a device the user removed comes back when Clippie restarts. */
    private fun saveAgain() {
        if (!isUnsaved)
            return
        save()
        updateState()
    }

    private fun shownProblem() = when {
        identity == null -> SyncProblem(SyncProblem.Kind.NO_KEY)
        isUnsaved -> SyncProblem(SyncProblem.Kind.NOT_SAVED)
        else -> problem
    }

    private fun updateState() {
        shown.value = SyncState(
            yours = devices.values.filterNot { it.isFriend }.map { it.toShown() }.sortedBy { it.name.lowercase() },
            friends = devices.values.filter { it.isFriend }.map { it.toShownFriend() }.sortedBy { it.name.lowercase() },
            nearby = nearby.values.map { NearbyDevice(it.id, it.name, it.look) }.sortedBy { it.name.lowercase() },
            isSearching = searching != null,
            asked = pairing.asked,
            request = pairing.request,
            problem = shownProblem(),
            isSending = isSending(),
        )
    }

    companion object {
        /**
         * Shorter than on a computer: Android cannot place much more on the clipboard,
         * or read it back from the history.
         */
        const val MAX_TEXT_LENGTH = 200_000

        fun isUsable(text: String) = text.length <= MAX_TEXT_LENGTH && text.isNotBlank()

        private const val PROTOCOL_VERSION = 1L
        private const val SEARCH_MS = 3500L
        private const val STRANGER_LIMIT_MS = 15_000L
        private const val GOODBYE_LIMIT_MS = 5_000L
        private const val MOST_STRANGERS = 8
        private const val MOST_FROM_ONE_ADDRESS = 3
        private const val MOST_NEARBY = 50
        private const val CONFIRM_LIMIT_MS = 10_000L
        /** Long enough to connect first, when Clippie was not running. */
        private const val FILES_WAIT_MS = 15_000L
        private const val SAME_MOMENT_MS = 5_000L
        /** On a local network, a device that is really there answers sooner. */
        private const val STUCK_MS = 1_000L
        private val RETRY_DELAYS_MS = listOf(1_000L, 5_000L, 20_000L)
    }
}
