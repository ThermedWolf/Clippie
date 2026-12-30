package io.github.thermedwolf.clippie.background

import android.app.Service
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.content.pm.ServiceInfo
import android.content.res.Configuration
import android.os.Build
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import android.util.Log
import io.github.thermedwolf.clippie.Choices
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.clippie
import io.github.thermedwolf.clippie.quick.EdgeHandle
import io.github.thermedwolf.clippie.sync.CopySender

/**
 * Keeps Clippie running while its screen is closed: to receive copies, to show the
 * edge handle, or for a moment to send one copy or to clear a password.
 */
class BackgroundService : Service() {
    /** What there is to do in the background. */
    data class Work(val receives: Boolean, val showsHandle: Boolean) {
        val isNeeded get() = receives || showsHandle

        companion object {
            fun now(context: Context) = context.clippie.run {
                val devices = sync.state.value
                of(context, preferences.choices.value, devices.yours.isNotEmpty() || devices.friends.isNotEmpty())
            }

            fun of(context: Context, choices: Choices, hasDevices: Boolean) = Work(
                receives = choices.receivesInBackground && hasDevices,
                showsHandle = choices.showsEdgeHandle && Settings.canDrawOverlays(context),
            )
        }
    }

    private val main = Handler(Looper.getMainLooper())
    private val stopSending = Runnable(::finishSending)
    private var isSending = false
    private var handle: EdgeHandle? = null

    // The phone may have missed another device calling out while its screen was off.
    private val wakeUp = object : BroadcastReceiver() {
        override fun onReceive(context: Context, intent: Intent) = clippie.sync.lookAround()
    }

    private fun finishSending() {
        // Images and files can take longer. A device that stops answering ends that by itself.
        if (clippie.sync.state.value.isSending) {
            main.postDelayed(stopSending, SENDING_MS)
            return
        }
        isSending = false
        clippie.letGo(Clippie.Reason.SENDING)
        stopIfDone()
    }

    override fun onBind(intent: Intent?) = null

    override fun onCreate() {
        super.onCreate()
        running = this
        registerReceiver(wakeUp, IntentFilter(Intent.ACTION_SCREEN_ON))
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int): Int {
        if (!enterForeground()) {
            stopSelf()
            return START_NOT_STICKY
        }
        if (intent?.action == ACTION_SEND_BRIEFLY) {
            isSending = true
            clippie.keepConnected(Clippie.Reason.SENDING)
            main.removeCallbacks(stopSending)
            main.postDelayed(stopSending, SENDING_MS)
        }
        refresh()
        return if (work.isNeeded) START_STICKY else START_NOT_STICKY
    }

    private val work get() = Work.now(this)

    private fun enterForeground(): Boolean = try {
        val notification = Notifications.background(this)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            val type = if (work.showsHandle && !work.receives) ServiceInfo.FOREGROUND_SERVICE_TYPE_SPECIAL_USE
            else ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE
            startForeground(Notifications.BACKGROUND_ID, notification, type)
        } else {
            startForeground(Notifications.BACKGROUND_ID, notification)
        }
        true
    } catch (error: IllegalStateException) {
        Log.w(TAG, "Android does not let Clippie run in the background now", error)
        false
    }

    private fun refresh() {
        val work = work
        if (work.receives)
            clippie.keepConnected(Clippie.Reason.BACKGROUND)
        else
            clippie.letGo(Clippie.Reason.BACKGROUND)
        // Not over Clippie itself: Android 10 would count it as covering the question to add a device.
        val showsHandle = work.showsHandle && !clippie.isOnScreen
        if (showsHandle && handle == null)
            handle = EdgeHandle(this, clippie.preferences).takeIf { it.show() }
        else if (!showsHandle)
            hideHandle()
        stopIfDone()
    }

    private fun hideHandle() {
        handle?.hide()
        handle = null
    }

    private fun stopIfDone() {
        if (!work.isNeeded && !isSending && !clippie.clipboard.holdsPrivate)
            stopSelf()
    }

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        handle?.place()
    }

    override fun onDestroy() {
        running = null
        unregisterReceiver(wakeUp)
        main.removeCallbacks(stopSending)
        hideHandle()
        clippie.letGo(Clippie.Reason.BACKGROUND)
        clippie.letGo(Clippie.Reason.SENDING)
        super.onDestroy()
    }

    companion object {
        private const val TAG = "Clippie"
        private const val ACTION_SEND_BRIEFLY = "io.github.thermedwolf.clippie.SEND_BRIEFLY"
        private const val SENDING_MS = 20_000L
        private var running: BackgroundService? = null

        /** Starts, adjusts or stops the service, whichever [work] asks for. */
        fun update(context: Context, work: Work) {
            if (work.isNeeded)
                start(context, Intent(context, BackgroundService::class.java))
            else
                refresh() // It stops itself, once nothing else needs it.
        }

        /** Looks again at what there is to do, if the service runs. */
        fun refresh() {
            running?.refresh()
        }

        /** Shows at the edge handle that a copy came in. False when that is not possible now. */
        fun showArrival(from: CopySender): Boolean = running?.handle?.showArrival(from) ?: false

        /** Without the service, Android may freeze Clippie before the copy is on its way. */
        fun sendBriefly(context: Context): Boolean =
            start(context, Intent(context, BackgroundService::class.java).setAction(ACTION_SEND_BRIEFLY))

        /** Without the service, Android may freeze Clippie before it clears a received password. */
        fun keepUntilPrivateIsGone(context: Context) {
            if (running == null)
                start(context, Intent(context, BackgroundService::class.java))
        }

        private fun start(context: Context, intent: Intent): Boolean = try {
            context.startForegroundService(intent)
            true
        } catch (error: IllegalStateException) {
            // Not allowed at this moment. Opening Clippie tries again.
            Log.w(TAG, "The background service could not start", error)
            false
        }
    }
}
