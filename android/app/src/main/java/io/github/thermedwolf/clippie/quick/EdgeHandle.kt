package io.github.thermedwolf.clippie.quick

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Rect
import android.os.Bundle
import android.provider.Settings
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import android.view.ViewConfiguration
import android.view.WindowManager
import android.view.accessibility.AccessibilityNodeInfo
import io.github.thermedwolf.clippie.MainActivity
import io.github.thermedwolf.clippie.Preferences
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.CopySender
import kotlin.math.abs

/**
 * The phone version of the bar: a thin strip on the left or right edge, over other apps.
 * Tap it to open Clippie, pull it inwards for the history, or hold it to move it up, down or to
 * the other side.
 */
class EdgeHandle(private val context: Context, private val preferences: Preferences) {
    private val windows = context.getSystemService(WindowManager::class.java)
    private val density = context.resources.displayMetrics.density
    private val colors = HandleColors.of(context, preferences.choices.value)
    private val view = HandleView(context)
    private val arrival = CopyArrival(context, colors)
    private val layout = WindowManager.LayoutParams(
        px(TOUCH_WIDTH), px(HEIGHT), WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
        PixelFormat.TRANSLUCENT,
    )

    private val isOnLeft get() = preferences.choices.value.isHandleOnLeft

    private fun px(dp: Int) = (dp * density).toInt()

    /** False when the user took away the permission. */
    fun show(): Boolean {
        if (!Settings.canDrawOverlays(context))
            return false
        useSavedPlace()
        windows.addView(view, layout)
        return true
    }

    fun hide() {
        arrival.cancel()
        windows.removeView(view)
    }

    /** A copy came in. False when it does not show, for example because the screen is off. */
    fun showArrival(from: CopySender): Boolean = !view.isMoving && arrival.show(from, layout, isOnLeft)

    /** Again, after the screen turned or a move ended. */
    fun place() {
        arrival.cancel()
        useSavedPlace()
        windows.updateViewLayout(view, layout)
        view.invalidate() // It may now be on the other side.
    }

    private val room get() = (context.resources.displayMetrics.heightPixels - layout.height).coerceAtLeast(1)

    @SuppressLint("RtlHardcoded") // The user chose a side of the screen, whatever the language.
    private fun useSavedPlace() {
        layout.gravity = Gravity.TOP or if (isOnLeft) Gravity.LEFT else Gravity.RIGHT
        layout.x = 0
        layout.y = (room * preferences.handlePosition).toInt()
    }

    /** [inwards] counts from the edge the handle is on. */
    private fun moveTo(inwards: Int, y: Int) {
        layout.x = inwards.coerceAtLeast(0)
        layout.y = y.coerceIn(0, room)
        windows.updateViewLayout(view, layout)
    }

    private fun settle(fingerX: Float) {
        preferences.handlePosition = layout.y.toFloat() / room
        val isOnLeft = fingerX < context.resources.displayMetrics.widthPixels / 2f
        preferences.change { it.copy(isHandleOnLeft = isOnLeft) }
        place()
    }

    private fun openClippie() = open(MainActivity::class.java)

    private fun openHistory() = open(HistorySheetActivity::class.java)

    private fun open(activity: Class<*>) =
        context.startActivity(Intent(context, activity).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))

    private inner class HandleView(context: Context) : View(context) {
        private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = colors.accent }
        // Keeps it visible on any background.
        private val outline = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = context.getColor(R.color.handle_outline) }
        private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop
        private val startMoving = Runnable {
            isMoving = true
            arrival.cancel()
            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
        }
        private var startX = 0f
        private var startY = 0f
        private var startTop = 0
        var isMoving = false
            private set

        init {
            contentDescription = context.getString(R.string.open_clippie)
            setOnClickListener { openClippie() }
        }

        // A screen reader cannot pull, so it gets the history as an action of its own.
        override fun onInitializeAccessibilityNodeInfo(info: AccessibilityNodeInfo) {
            super.onInitializeAccessibilityNodeInfo(info)
            val label = context.getString(R.string.open_history)
            info.addAction(AccessibilityNodeInfo.AccessibilityAction(R.id.action_open_history, label))
        }

        override fun performAccessibilityAction(action: Int, arguments: Bundle?): Boolean {
            if (action != R.id.action_open_history)
                return super.performAccessibilityAction(action, arguments)
            openHistory()
            return true
        }

        override fun onDraw(canvas: Canvas) {
            if (isOnLeft)
                canvas.scale(-1f, 1f, width / 2f, 0f) // Drawn below for the right side.
            val line = px(1).toFloat()
            val left = (width - px(STRIP_WIDTH)).toFloat()
            val radius = px(STRIP_WIDTH) / 2f
            canvas.drawRoundRect(left - line, 0f, width.toFloat(), height.toFloat(), radius + line, radius + line, outline)
            canvas.drawRoundRect(left, line, width - line, height - line, radius, radius, fill)
        }

        override fun onSizeChanged(width: Int, height: Int, oldWidth: Int, oldHeight: Int) {
            super.onSizeChanged(width, height, oldWidth, oldHeight)
            // Otherwise pulling it would go back in the app below.
            systemGestureExclusionRects = listOf(Rect(0, 0, width, height))
        }

        private fun inwards(event: MotionEvent) =
            if (isOnLeft) event.rawX - startX else startX - event.rawX

        @SuppressLint("ClickableViewAccessibility") // A tap does call performClick.
        override fun onTouchEvent(event: MotionEvent): Boolean {
            when (event.actionMasked) {
                MotionEvent.ACTION_DOWN -> {
                    startX = event.rawX
                    startY = event.rawY
                    startTop = layout.y
                    isMoving = false
                    postDelayed(startMoving, ViewConfiguration.getLongPressTimeout().toLong())
                }
                MotionEvent.ACTION_MOVE -> when {
                    isMoving -> moveTo(inwards(event).toInt(), startTop + (event.rawY - startY).toInt())
                    abs(event.rawX - startX) > touchSlop || abs(event.rawY - startY) > touchSlop -> removeCallbacks(startMoving)
                }
                MotionEvent.ACTION_UP -> {
                    removeCallbacks(startMoving)
                    val isPull = inwards(event) > touchSlop
                    val isTap = abs(event.rawX - startX) <= touchSlop && abs(event.rawY - startY) <= touchSlop
                    if (isMoving)
                        settle(event.rawX)
                    else if (isPull)
                        openHistory()
                    else if (isTap)
                        performClick()
                    isMoving = false
                }
                MotionEvent.ACTION_CANCEL -> {
                    removeCallbacks(startMoving)
                    if (isMoving)
                        place()
                    isMoving = false
                }
            }
            return true
        }
    }

    companion object {
        /** Wider than what is drawn, to be easy to touch without covering much of the app. */
        private const val TOUCH_WIDTH = 24
        internal const val STRIP_WIDTH = 6
        private const val HEIGHT = 96
    }
}
