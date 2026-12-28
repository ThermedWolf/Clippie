package io.github.thermedwolf.clippie.background

import android.accessibilityservice.AccessibilityService
import android.app.KeyguardManager
import android.content.res.Configuration
import android.graphics.PixelFormat
import android.os.Handler
import android.os.Looper
import android.view.View
import android.view.WindowManager
import android.view.accessibility.AccessibilityEvent
import io.github.thermedwolf.clippie.clipboard.CopySigns
import io.github.thermedwolf.clippie.clippie

/**
 * Notices that something was copied in another app, and saves it. Android tells no app
 * about that, so this looks for the signs: the preview the system shows of a new copy
 * (since Android 13), or a tap on a button that says "Copy". It reads nothing else.
 */
class CopyWatcher : AccessibilityService() {
    private val main = Handler(Looper.getMainLooper())
    private val look = Runnable(::lookAtClipboard)
    private val stopLooking = Runnable(::removeWindow)
    private lateinit var signs: CopySigns
    private var window: View? = null
    private var previewWindow = NO_WINDOW

    override fun onServiceConnected() = readCommands()

    override fun onConfigurationChanged(newConfig: Configuration) {
        super.onConfigurationChanged(newConfig)
        readCommands() // The language may have changed.
    }

    private fun readCommands() {
        signs = CopySigns(listOf(getString(android.R.string.copy), getString(android.R.string.cut)))
    }

    override fun onAccessibilityEvent(event: AccessibilityEvent) {
        val isCopy = when (event.eventType) {
            AccessibilityEvent.TYPE_VIEW_CLICKED -> event.packageName != packageName && isCopyButton(event)
            AccessibilityEvent.TYPE_WINDOW_STATE_CHANGED -> isNewPreview(event) && !clippie.clipboard.hasJustPlaced
            AccessibilityEvent.TYPE_WINDOWS_CHANGED -> isPreviewGone(event)
            else -> false
        }
        if (!isCopy)
            return
        // The app may still be busy copying. Both signs often come for one copy.
        main.removeCallbacks(look)
        main.postDelayed(look, SETTLE_MS)
    }

    private fun isCopyButton(event: AccessibilityEvent) =
        (event.text + event.contentDescription).any { it != null && signs.isCopyButton(it) }

    private fun isNewPreview(event: AccessibilityEvent): Boolean {
        val isPreview = event.packageName == SYSTEM_UI
            && event.source?.findAccessibilityNodeInfosByViewId(PREVIEW).orEmpty().isNotEmpty()
        if (isPreview)
            previewWindow = event.windowId
        return isPreview
    }

    /** What is copied while the preview is still there changes it without a sign, so look again at the end. */
    private fun isPreviewGone(event: AccessibilityEvent): Boolean {
        val isGone = event.windowId == previewWindow && event.windowChanges and AccessibilityEvent.WINDOWS_CHANGE_REMOVED != 0
        if (isGone)
            previewWindow = NO_WINDOW
        return isGone
    }

    /** Android lets an app read the clipboard while it has the focus, so this takes it for a moment. */
    private fun lookAtClipboard() {
        if (window != null || getSystemService(KeyguardManager::class.java).isKeyguardLocked)
            return
        val view = FocusView()
        try {
            getSystemService(WindowManager::class.java).addView(view, focusLayout())
        } catch (_: WindowManager.BadTokenException) {
            return // The user is just turning this service off.
        }
        window = view
        main.postDelayed(stopLooking, GIVE_UP_MS)
    }

    private fun focusLayout() = WindowManager.LayoutParams(
        1, 1, WindowManager.LayoutParams.TYPE_ACCESSIBILITY_OVERLAY,
        // Not using the keyboard itself, so the one that is open stays.
        WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE or WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL
            or WindowManager.LayoutParams.FLAG_ALT_FOCUSABLE_IM,
        PixelFormat.TRANSPARENT,
    )

    private fun removeWindow() {
        main.removeCallbacks(stopLooking)
        window?.let(getSystemService(WindowManager::class.java)::removeViewImmediate)
        window = null
    }

    override fun onInterrupt() {}

    override fun onDestroy() {
        main.removeCallbacks(look)
        removeWindow()
        super.onDestroy()
    }

    private inner class FocusView : View(this) {
        override fun onWindowFocusChanged(hasWindowFocus: Boolean) {
            super.onWindowFocusChanged(hasWindowFocus)
            if (!hasWindowFocus)
                return
            clippie.saveNewCopy()
            main.post(stopLooking) // Not while Android is still calling this view.
        }
    }

    private companion object {
        const val NO_WINDOW = -1
        const val SYSTEM_UI = "com.android.systemui"
        const val PREVIEW = "com.android.systemui:id/clipboard_ui"
        const val SETTLE_MS = 150L
        const val GIVE_UP_MS = 1000L
    }
}
