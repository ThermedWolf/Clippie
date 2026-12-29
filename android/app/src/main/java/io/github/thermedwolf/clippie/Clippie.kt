package io.github.thermedwolf.clippie

import android.content.Context
import android.net.wifi.WifiManager
import android.os.Build
import android.provider.Settings
import io.github.thermedwolf.clippie.background.BackgroundService
import io.github.thermedwolf.clippie.background.NetworkWatcher
import io.github.thermedwolf.clippie.background.Notifications
import io.github.thermedwolf.clippie.clipboard.FoundCopy
import io.github.thermedwolf.clippie.clipboard.PhoneClipboard
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.History
import io.github.thermedwolf.clippie.history.HistoryStore
import io.github.thermedwolf.clippie.quick.HandleColors
import io.github.thermedwolf.clippie.sync.DeviceLook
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

/** What became of a copy the user wanted to save. */
enum class SaveResult(val message: Int) {
    SAVED(R.string.saved),
    PRIVATE_SENT(R.string.private_sent),
    PRIVATE_NOT_SENT(R.string.private_not_sent),
    PRIVATE_IGNORED(R.string.private_ignored),
    ALREADY_SAVED(R.string.already_saved),
    TOO_LONG(R.string.too_long),
    NOTHING(R.string.nothing_to_save),
}

/** Creates every part and connects them, as main.cpp does on the desktop. Used on the main thread. */
class Clippie(private val context: Context) {
    /** Why the connections with other devices are open. */
    enum class Reason { APP_ON_SCREEN, BACKGROUND, SENDING }

    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    val preferences = Preferences(context)
    val clipboard = PhoneClipboard(context, onPrivateGone = ::continueInBackground)
    val updates = Updates(context, preferences, scope)
    val history = History(HistoryStore(context), preferences, scope)
    val sync = DeviceSync(
        AndroidIdentity.loadOrCreate(), DeviceStorage(File(context.filesDir, "devices.json")),
        DeviceSync.Options(phoneName()), Receiver(),
    )
    private val network = NetworkWatcher(context, sync::lookAround)
    private val broadcasts = context.getSystemService(WifiManager::class.java)
        ?.createMulticastLock("clippie:devices")?.apply { setReferenceCounted(false) }
    private val reasons = mutableSetOf<Reason>()

    init {
        Notifications.createChannels(context)
        scope.launch {
            preferences.choices.collect {
                sync.setLook(it.barSide, hexOf(HandleColors.of(context, it).accent))
                sync.setDiscoverable(it.isDiscoverable)
                if (!it.sharesPrivate)
                    sync.forgetPrivateCopy()
            }
        }
        scope.launch {
            history.state.map { it.canUndoClear }.distinctUntilChanged().collect { if (it) sync.forgetWaitingCopies() }
        }
        scope.launch {
            val hasDevices = sync.state.map { it.yours.isNotEmpty() }
            combine(preferences.choices, hasDevices) { choices, has -> BackgroundService.Work.of(context, choices, has) }
                .distinctUntilChanged().collect { BackgroundService.update(context, it) }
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
        history.add(text)
        share(text)
        return SaveResult.SAVED
    }

    fun save(copy: FoundCopy?): SaveResult {
        if (copy == null)
            return SaveResult.NOTHING
        preferences.lastSeenCopy = copy.timestamp
        return when {
            copy.isOurs -> SaveResult.ALREADY_SAVED
            copy.isPrivate -> savePrivate(copy.text)
            else -> save(copy.text)
        }
    }

    /** Without being asked, so each copy once: one from before a cleared history must not come back. */
    fun saveNewCopy() {
        val copy = clipboard.read() ?: return
        // Not "newer than": after the clock is set back, nothing would be saved for a while.
        if (copy.timestamp != preferences.lastSeenCopy)
            save(copy)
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
        sync.sharePrivate(text)
        return SaveResult.PRIVATE_SENT
    }

    private fun share(text: String) {
        if (sync.state.value.yours.isEmpty())
            return
        sync.share(text)
        if (reasons.isEmpty())
            BackgroundService.sendBriefly(context)
    }

    /** Puts a saved copy on the clipboard. Like any new copy, it moves to the front and goes to the other devices. */
    suspend fun copyAgain(clip: Clip): Boolean {
        val text = history.text(clip) ?: return false
        if (!clipboard.place(text))
            return false
        save(text)
        return true
    }

    private inner class Receiver : DeviceSync.Receiver {
        override fun copyReceived(text: String, late: Boolean, from: DeviceLook) {
            history.add(text)
            // A late copy must not replace what the user copied since.
            if (!late)
                scope.launch {
                    if (clipboard.place(text))
                        BackgroundService.showArrival(from)
                }
        }

        override fun privateCopyReceived(text: String, from: DeviceLook) {
            scope.launch {
                if (clipboard.placePrivate(text)) {
                    BackgroundService.keepUntilPrivateIsGone(context)
                    BackgroundService.showArrival(from)
                }
            }
        }
    }

    private fun phoneName() =
        Settings.Global.getString(context.contentResolver, Settings.Global.DEVICE_NAME)?.takeIf { it.isNotBlank() } ?: Build.MODEL
}
