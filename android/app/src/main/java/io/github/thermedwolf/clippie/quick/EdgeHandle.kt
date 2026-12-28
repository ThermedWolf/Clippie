package io.github.thermedwolf.clippie.quick

import android.annotation.SuppressLint
import android.content.Context
import android.content.Intent
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.PixelFormat
import android.graphics.Rect
import android.provider.Settings
import android.view.Gravity
import android.view.HapticFeedbackConstants
import android.view.MotionEvent
import android.view.View
import android.view.ViewConfiguration
import android.view.WindowManager
import io.github.thermedwolf.clippie.Preferences
import io.github.thermedwolf.clippie.R
import kotlin.math.abs

/**
 * The phone version of the bar: a thin strip on the right edge, over other apps.
 * Tap it or pull it inwards for the history; hold it to move it up or down.
 */
class EdgeHandle(private val context: Context, private val preferences: Preferences) {
    private val windows = context.getSystemService(WindowManager::class.java)
    private val density = context.resources.displayMetrics.density
    private val view = HandleView(context)
    private val layout = WindowManager.LayoutParams(
        px(TOUCH_WIDTH), px(HEIGHT), WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_NOT_TOUCH_MODAL,
        PixelFormat.TRANSLUCENT,
    ).apply { gravity = Gravity.TOP or Gravity.END }

    private fun px(dp: Int) = (dp * density).toInt()

    /** False when the user took away the permission. */
    fun show(): Boolean {
        if (!Settings.canDrawOverlays(context))
            return false
        layout.y = positionOnScreen()
        windows.addView(view, layout)
        return true
    }

    fun hide() = windows.removeView(view)

    /** Again, after the screen turned. */
    fun place() = moveTo(positionOnScreen())

    private val room get() = (context.resources.displayMetrics.heightPixels - layout.height).coerceAtLeast(1)

    private fun positionOnScreen() = (room * preferences.handlePosition).toInt()

    private fun moveTo(y: Int) {
        layout.y = y.coerceIn(0, room)
        windows.updateViewLayout(view, layout)
    }

    private fun openHistory() =
        context.startActivity(Intent(context, HistorySheetActivity::class.java).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))

    private inner class HandleView(context: Context) : View(context) {
        private val fill = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = context.getColor(R.color.handle) }
        // Keeps it visible on any background.
        private val outline = Paint(Paint.ANTI_ALIAS_FLAG).apply { color = context.getColor(R.color.handle_outline) }
        private val touchSlop = ViewConfiguration.get(context).scaledTouchSlop
        private val startMoving = Runnable {
            isMoving = true
            performHapticFeedback(HapticFeedbackConstants.LONG_PRESS)
        }
        private var startX = 0f
        private var startY = 0f
        private var startTop = 0
        private var isMoving = false

        init {
            contentDescription = context.getString(R.string.open_history)
            setOnClickListener { openHistory() }
        }

        override fun onDraw(canvas: Canvas) {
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
                    isMoving -> moveTo(startTop + (event.rawY - startY).toInt())
                    abs(event.rawX - startX) > touchSlop || abs(event.rawY - startY) > touchSlop -> removeCallbacks(startMoving)
                }
                MotionEvent.ACTION_UP -> {
                    removeCallbacks(startMoving)
                    val isPull = startX - event.rawX > touchSlop
                    val isTap = abs(event.rawX - startX) <= touchSlop && abs(event.rawY - startY) <= touchSlop
                    if (isMoving)
                        preferences.handlePosition = layout.y.toFloat() / room
                    else if (isPull || isTap)
                        performClick()
                }
                MotionEvent.ACTION_CANCEL -> removeCallbacks(startMoving)
            }
            return true
        }
    }

    private companion object {
        /** Wider than what is drawn, to be easy to touch without covering much of the app. */
        const val TOUCH_WIDTH = 24
        const val STRIP_WIDTH = 6
        const val HEIGHT = 96
    }
}
