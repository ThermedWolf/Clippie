package io.github.thermedwolf.clippie.quick

import android.animation.AnimatorSet
import android.animation.TimeInterpolator
import android.animation.ValueAnimator
import android.content.Context
import android.graphics.Canvas
import android.graphics.Paint
import android.graphics.PixelFormat
import android.hardware.input.InputManager
import android.os.Build
import android.os.PowerManager
import android.provider.Settings
import android.view.View
import android.view.WindowManager
import android.view.animation.AccelerateInterpolator
import android.view.animation.DecelerateInterpolator
import androidx.core.animation.doOnEnd
import androidx.core.graphics.ColorUtils
import androidx.core.graphics.withSave
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.DeviceKind
import io.github.thermedwolf.clippie.ui.DeviceDrawing
import kotlin.math.min

/**
 * Shows that a copy came from another device, as CopyArrival.qml does on the desktop:
 * a card with that device slides out of the edge handle and then merges back into it.
 */
class CopyArrival(private val context: Context) {
    private val windows = context.getSystemService(WindowManager::class.java)
    private val density = context.resources.displayMetrics.density
    private val card = CardView(context)
    private var animation: AnimatorSet? = null

    /** [handle] is where the edge handle is now. */
    fun show(kind: DeviceKind, handle: WindowManager.LayoutParams, isOnLeft: Boolean) {
        cancel()
        val isSeen = context.getSystemService(PowerManager::class.java).isInteractive
        if (!isSeen || !ValueAnimator.areAnimatorsEnabled() || !Settings.canDrawOverlays(context))
            return
        card.kind = kind
        card.isOnLeft = isOnLeft
        card.out = 0f
        windows.addView(card, layoutOver(handle))
        animation = AnimatorSet().apply {
            playSequentially(
                slide(0f, 1f, ARRIVAL_MS, DecelerateInterpolator(CUBIC)),
                slide(1f, 0f, RETURN_MS, AccelerateInterpolator(CUBIC)).apply { startDelay = SHOWN_MS },
            )
            doOnEnd { // Also when cancelled.
                animation = null
                windows.removeViewImmediate(card)
            }
            start()
        }
    }

    fun cancel() {
        animation?.cancel()
    }

    private fun slide(from: Float, to: Float, duration: Long, curve: TimeInterpolator) = ValueAnimator.ofFloat(from, to).apply {
        this.duration = duration
        interpolator = curve
        addUpdateListener { card.out = it.animatedValue as Float }
    }

    private fun layoutOver(handle: WindowManager.LayoutParams) = WindowManager.LayoutParams(
        ((EdgeHandle.STRIP_WIDTH + GAP + CARD_WIDTH) * density).toInt(), handle.height,
        WindowManager.LayoutParams.TYPE_APPLICATION_OVERLAY,
        WindowManager.LayoutParams.FLAG_NOT_FOCUSABLE or WindowManager.LayoutParams.FLAG_NOT_TOUCHABLE,
        PixelFormat.TRANSLUCENT,
    ).apply {
        gravity = handle.gravity
        x = handle.x
        y = handle.y
        // Android does not pass touches on to the app below a window that is less see-through.
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
            alpha = context.getSystemService(InputManager::class.java).maximumObscuringOpacityForTouch
    }

    private inner class CardView(context: Context) : View(context) {
        private val accent = context.getColor(R.color.handle)
        private val surface = context.getColor(R.color.arrival_card)
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val picture = DeviceDrawing(
            line = context.getColor(R.color.arrival_line), screen = context.getColor(R.color.arrival_screen), bar = accent,
        )
        var kind = DeviceKind.UNKNOWN
        var isOnLeft = false

        /** 0 is the strip of the handle, 1 the card beside it. */
        var out = 0f
            set(value) {
                field = value
                invalidate()
            }

        private fun between(strip: Float, card: Float) = strip + (card - strip) * out

        override fun onDraw(canvas: Canvas) {
            canvas.scale(density, density)
            val windowWidth = width / density
            val middle = height / density / 2
            if (isOnLeft)
                canvas.scale(-1f, 1f, windowWidth / 2, 0f) // Drawn below for the right side.
            // The strip as the handle draws it, inside its outline of 1 dp.
            val right = windowWidth - between(1f, (EdgeHandle.STRIP_WIDTH + GAP).toFloat())
            val cardWidth = between(EdgeHandle.STRIP_WIDTH - 1f, CARD_WIDTH.toFloat())
            val cardHeight = between(2 * middle - 2f, CARD_HEIGHT.toFloat())
            drawCard(canvas, right - cardWidth, middle - cardHeight / 2, cardWidth, cardHeight)
            drawPicture(canvas, right - cardWidth / 2, middle)
        }

        private fun drawCard(canvas: Canvas, left: Float, top: Float, width: Float, height: Float) {
            val radius = min(CARD_RADIUS, min(width, height) / 2)
            paint.color = accent
            canvas.drawRoundRect(left, top, left + width, top + height, radius, radius, paint)
            paint.color = ColorUtils.blendARGB(accent, surface, out)
            val inner = radius - BORDER
            canvas.drawRoundRect(left + BORDER, top + BORDER, left + width - BORDER, top + height - BORDER, inner, inner, paint)
        }

        private fun drawPicture(canvas: Canvas, centreX: Float, centreY: Float) = canvas.withSave {
            translate(centreX, centreY)
            scale(out, out)
            translate(-DeviceDrawing.WIDTH / 2f, -DeviceDrawing.HEIGHT / 2f)
            saveLayerAlpha(0f, 0f, DeviceDrawing.WIDTH.toFloat(), DeviceDrawing.HEIGHT.toFloat(), (out * out * 255).toInt())
            picture.draw(this, kind)
            restore()
        }
    }

    // The same sizes and times as in Tokens.qml.
    private companion object {
        const val CARD_WIDTH = 72
        const val CARD_HEIGHT = 48
        const val CARD_RADIUS = 12f
        const val GAP = 8
        const val BORDER = 2f
        const val ARRIVAL_MS = 260L
        const val SHOWN_MS = 900L
        const val RETURN_MS = 380L
        /** Android's curves take half the power. */
        const val CUBIC = 1.5f
    }
}
