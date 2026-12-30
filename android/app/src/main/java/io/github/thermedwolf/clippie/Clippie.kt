package io.github.thermedwolf.clippie

import android.content.Context
import android.net.Uri
import android.net.wifi.WifiManager
import android.os.Build
import android.provider.Settings
import android.widget.Toast
import io.github.thermedwolf.clippie.background.BackgroundService
import io.github.thermedwolf.clippie.background.NetworkWatcher
import io.github.thermedwolf.clippie.background.Notifications
import io.github.thermedwolf.clippie.background.StartReceiver
import io.github.thermedwolf.clippie.clipboard.FoundCopy
import io.github.thermedwolf.clippie.clipboard.PhoneClipboard
import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.CopyProvider
import io.github.thermedwolf.clippie.copies.FriendSender
import io.github.thermedwolf.clippie.copies.ImageReader
import io.github.thermedwolf.clippie.copies.OtherApps
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.ClipContent
import io.github.thermedwolf.clippie.history.History
import io.github.thermedwolf.clippie.history.HistoryStore
import io.github.thermedwolf.clippie.quick.FriendShortcuts
import io.github.thermedwolf.clippie.quick.HandleColors
import io.github.thermedwolf.clippie.sync.CopySender
import io.github.thermedwolf.clippie.sync.DeviceStatus
import io.github.thermedwolf.clippie.sync.DeviceStorage
import io.github.thermedwolf.clippie.sync.DeviceSync
import io.github.thermedwolf.clippie.update.Updates
import java.io.File
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.flow.combine
import kotlinx.coroutines.flow.distinctUntilChanged
import kotlinx.coroutines.flow.map
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** What became of a copy the user wanted to save. */
enum class SaveResult(val message: Int) {
    SAVED(R.string.saved),
    PRIVATE_SENT(R.string.private_sent),
    PRIVATE_NOT_SENT(R.string.private_not_sent),
    PRIVATE_IGNORED(R.string.private_ignored),
    ALREADY_SAVED(R.string.already_saved),
    TOO_LONG(R.string.too_long),
    NOTHING(R.string.nothing_to_save),
    IMAGE_NOT_USABLE(R.string.image_not_usable),
    IMAGE_NOT_SAVED(R.string.image_not_saved),
    FILES_SENDING(R.string.files_sending),
    FILES_TURNED_OFF(R.string.files_turned_off),
    FILES_NO_DEVICE(R.string.files_no_device),
    FILES_NOT_USABLE(R.string.files_not_usable),
}

/** Creates every part and connects them, as main.cpp does on the desktop. Used on the main thread. */
class Clippie(private val context: Context) {
    /** Why the connections with other devices are open. */
    enum class Reason { APP_ON_SCREEN, BACKGROUND, SENDING }

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    val preferences = Preferences(context)
    val clipboard = PhoneClipboard(context, onPrivateGone = ::continueInBackground)
    val updates = Updates(context, preferences, scope)
    private val receivedFolder = File(context.filesDir, "received")
    private val receivedFiles = ReceivedFiles(receivedFolder)
    private val otherApps = OtherApps(context)
    val history = History(
        HistoryStore(context, File(context.filesDir, "pictures"), receivedFolder), receivedFiles, preferences, scope,
    )
    /** Goes up with each new copy, so an image that takes a while does not replace a newer one. */
    private var newest = 0
    private val decoding = Dispatchers.Default.limitedParallelism(1) // Several at once could fill the memory.
    val sync = DeviceSync(
        AndroidIdentity.loadOrCreate(), DeviceStorage(File(context.filesDir, "devices.json")),
        DeviceSync.Options(phoneName(), receivedFiles, ImageReader::check), Receiver(),
    )
    val friendShortcuts = FriendShortcuts(context, preferences)
    val friendSender = FriendSender(sync, history, otherApps, ::readImage, ::ownCopy) { friend ->
        if (reasons.isEmpty())
            BackgroundService.sendBriefly(context)
        scope.launch { friendShortcuts.used(friend.id) }
    }
    private var arrivalMessage: Toast? = null
    private val network = NetworkWatcher(context, sync::lookAround)
    private val broadcasts = context.getSystemService(WifiManager::class.java)
        ?.createMulticastLock("clippie:devices")?.apply { setReferenceCounted(false) }
    private val reasons = mutableSetOf<Reason>()

    init {
        Notifications.createChannels(context)
        CopyProvider.openedFolder(context).deleteRecursively()
        planRemoval()
        scope.launch {
            preferences.choices.collect {
                sync.setLook(it.barSide, hexOf(HandleColors.of(context, it).accent))
                sync.setDiscoverable(it.isDiscoverable)
                if (!it.sharesPrivate)
                    sync.forgetPrivateCopy()
                if (!it.sharesFiles)
                    sync.forgetFiles()
            }
        }
        scope.launch {
            history.state.map { it.canUndoClear }.distinctUntilChanged().collect { if (it) sync.forgetWaitingCopies() }
        }
        scope.launch {
            val hasDevices = sync.state.map { it.yours.isNotEmpty() || it.friends.isNotEmpty() }
            combine(preferences.choices, hasDevices) { choices, has -> BackgroundService.Work.of(context, choices, has) }
                .distinctUntilChanged().collect { BackgroundService.update(context, it) }
        }
        scope.launch {
            sync.state.map { state -> state.friends.map { it.copy(isConnected = true) } }.distinctUntilChanged().collect(friendShortcuts::offer)
        }
        scope.launch {
            sync.state.map { it.request }.distinctUntilChanged().collect {
                Notifications.showRequest(context, it.takeIf { !isOnScreen })
            }
        }
    }

    val isOnScreen get() = Reason.APP_ON_SCREEN in reasons

    fun keepConnected(reason: Reason) {
        reasons += reason
        applyReasons()
        if (reason == Reason.APP_ON_SCREEN)
            Notifications.showRequest(context, null) // The app itself asks now.
    }

    fun letGo(reason: Reason) {
        reasons -= reason
        // Already before the service runs, or the connection would close first.
        if (reasons.isEmpty() && reason == Reason.APP_ON_SCREEN && sync.state.value.isSending && BackgroundService.sendBriefly(context))
            reasons += Reason.SENDING
        applyReasons()
        if (reason == Reason.APP_ON_SCREEN) {
            Notifications.showRequest(context, sync.state.value.request.takeIf { reasons.isNotEmpty() })
            BackgroundService.refresh() // Brings the edge handle back.
        }
    }

    /** Also after the user gave a permission that was missing before. */
    fun continueInBackground() = BackgroundService.update(context, BackgroundService.Work.now(context))

    private fun applyReasons() {
        network.setWatching(reasons.isNotEmpty())
        hearBroadcasts(isOnScreen || Reason.SENDING in reasons)
        sync.setActive(reasons.isNotEmpty())
    }

    // Costs battery, so not all the time: in the background, the phone calls out
    // itself and its devices then connect to it.
    private fun hearBroadcasts(hear: Boolean) {
        val lock = broadcasts ?: return
        if (hear)
            lock.acquire()
        else if (lock.isHeld)
            lock.release()
    }

    /** Saves a text the user picked, and sends it to the other devices. */
    fun save(text: String): SaveResult {
        if (text.isBlank())
            return SaveResult.NOTHING
        if (!DeviceSync.isUsable(text))
            return SaveResult.TOO_LONG
        copiedHere()
        history.add(text)
        share { sync.share(text) }
        return SaveResult.SAVED
    }

    private fun copiedHere(): Int {
        sync.copiedHere()
        return ++newest
    }

    suspend fun save(copy: FoundCopy?): SaveResult {
        if (copy == null)
            return SaveResult.NOTHING
        preferences.lastSeenCopy = copy.timestamp
        return when {
            copy.isOurs -> SaveResult.ALREADY_SAVED
            copy.isPrivate && copy.addresses.isNotEmpty() -> SaveResult.PRIVATE_IGNORED
            copy.isPrivate -> savePrivate(copy.text)
            copy.addresses.isNotEmpty() -> save(copy.addresses)
            else -> save(copy.text)
        }
    }

    /** An image goes into the history and to the other devices, and files only to the devices. */
    suspend fun save(addresses: List<Uri>): SaveResult {
        val single = addresses.singleOrNull()
        return when {
            addresses.isEmpty() || !addresses.all(otherApps::isForeign) -> SaveResult.NOTHING
            single != null && otherApps.isImage(single) -> saveImage(single)
            else -> sendFiles(addresses)
        }
    }

    private suspend fun saveImage(address: Uri): SaveResult {
        copiedHere()
        val image = readImage(address) ?: return SaveResult.IMAGE_NOT_USABLE
        share { sync.shareImage(image.png) }
        return if (history.addImage(image) == null) SaveResult.IMAGE_NOT_SAVED else SaveResult.SAVED
    }

    private suspend fun readImage(address: Uri): ClipImage? =
        otherApps.bytes(address)?.let { withContext(decoding) { ImageReader.read(it) } }

    /** Null unless these are exactly the addresses Clippie gives that copy, since any app can make some up. */
    private suspend fun ownCopy(addresses: List<Uri>): Clip? =
        addresses.firstOrNull()?.let(CopyProvider::idIn)?.let { history.clip(it) }
            ?.takeIf { CopyProvider.addressesOf(context, it) == addresses }

    /** They stay out of the history: Android lets Clippie see another app's files only for a moment. */
    suspend fun sendFiles(addresses: List<Uri>): SaveResult {
        if (addresses.isEmpty() || !addresses.all(otherApps::isForeign))
            return SaveResult.NOTHING
        if (!preferences.choices.value.sharesFiles)
            return SaveResult.FILES_TURNED_OFF
        if (sync.state.value.yours.none { it.takesFiles })
            return SaveResult.FILES_NO_DEVICE
        val files = otherApps.files(addresses) ?: return SaveResult.FILES_NOT_USABLE
        copiedHere()
        share { sync.shareFiles(files) }
        return SaveResult.FILES_SENDING
    }

    /** Without being asked, so each copy once: one from before a cleared history must not come back. */
    fun saveNewCopy() {
        val copy = clipboard.read() ?: return
        // Not "newer than": after the clock is set back, nothing would be saved for a while.
        if (copy.timestamp != preferences.lastSeenCopy)
            scope.launch { save(copy) }
    }

    private fun savePrivate(text: String): SaveResult {
        val allowed = sync.state.value.yours.filter { it.sync && it.sharesPrivate }
        if (!preferences.choices.value.sharesPrivate || allowed.isEmpty())
            return SaveResult.PRIVATE_IGNORED
        if (!DeviceSync.isUsable(text))
            return SaveResult.TOO_LONG
        // A private copy never waits for a device that is away.
        if (allowed.none { it.status == DeviceStatus.CONNECTED })
            return SaveResult.PRIVATE_NOT_SENT
        copiedHere()
        sync.sharePrivate(text)
        return SaveResult.PRIVATE_SENT
    }

    private fun share(send: () -> Unit) {
        if (sync.state.value.yours.isEmpty())
            return
        send()
        if (reasons.isEmpty())
            BackgroundService.sendBriefly(context)
    }

    /** Puts a saved copy on the clipboard. Like any new copy, it moves to the front and goes to the other devices. */
    suspend fun copyAgain(clip: Clip): Boolean = when (clip.content) {
        is ClipContent.Text -> history.text(clip)?.takeIf(clipboard::place)?.also(::save) != null
        is ClipContent.Image -> {
            val png = history.picture(clip)
            (png != null && placeAgain(clip)).also { if (it) share { sync.shareImage(png!!) } }
        }
        // They came from another device, and are not sent again.
        is ClipContent.Files -> clip.content.files.all { it.isFile } && placeAgain(clip)
    }

    private fun placeAgain(clip: Clip): Boolean {
        if (!clipboard.place(CopyProvider.addressesOf(context, clip)))
            return false
        copiedHere()
        history.moveToFront(clip)
        return true
    }

    /** Received files only stay for a while. */
    fun removeOldFiles() {
        scope.launch(Dispatchers.IO) {
            receivedFiles.removeOld()
            history.refresh()
            planRemoval()
        }
    }

    private fun planRemoval() {
        receivedFiles.nextRemoval()?.let { StartReceiver.planRemoval(context, it) }
    }

    private inner class Receiver : DeviceSync.Receiver {
        override fun copyReceived(text: String, late: Boolean, from: CopySender) {
            history.add(text, from.isFriend)
            scope.launch {
                // A late copy must not replace what the user copied since.
                if (late) {
                    showLateArrival(from)
                    return@launch
                }
                newest++
                if (clipboard.place(text))
                    showArrival(from)
            }
        }

        override fun privateCopyReceived(text: String, from: CopySender) {
            scope.launch {
                newest++
                if (clipboard.placePrivate(text)) {
                    BackgroundService.keepUntilPrivateIsGone(context)
                    showArrival(from)
                }
            }
        }

        override fun imageReceived(image: ClipImage, late: Boolean, from: CopySender) =
            received(late, from) { history.addImage(image, from.isFriend).also { if (it == null) say(R.string.image_not_saved_here) } }

        override fun filesReceived(files: List<File>, late: Boolean, from: CopySender) {
            planRemoval()
            received(late, from) { history.addFiles(files, from.isFriend) }
        }

        private fun received(late: Boolean, from: CopySender, save: suspend () -> Clip?) {
            scope.launch {
                val moment = if (late) null else ++newest
                val clip = save() ?: return@launch
                if (late)
                    showLateArrival(from)
                else if (moment == newest && clipboard.place(CopyProvider.addressesOf(context, clip)))
                    showArrival(from)
            }
        }

        /** The user has no other sign of what a friend sent earlier. */
        private fun showLateArrival(from: CopySender) {
            if (from.friendName != null)
                showArrival(from)
        }

        /** Who sent it always shows when it was a friend, also without the edge handle. */
        private fun showArrival(from: CopySender) {
            if (BackgroundService.showArrival(from) || from.friendName == null)
                return
            arrivalMessage?.cancel() // Several can arrive at once.
            arrivalMessage = Toast.makeText(context, context.getString(R.string.friend_shared, from.friendName), Toast.LENGTH_LONG)
                .apply { show() }
        }

        override fun filesNotSent() {
            scope.launch { say(R.string.files_not_sent) }
        }

        override fun friendMissedCopy(name: String) {
            scope.launch { say(R.string.friend_missed_copy, name) }
        }
    }

    private fun say(message: Int, vararg names: String) = Toast.makeText(context, context.getString(message, *names), Toast.LENGTH_LONG).show()

    private fun phoneName() =
        Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() } ?: Build.MODEL
}
