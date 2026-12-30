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
import android.text.TextPaint
import android.text.TextUtils
import android.view.View
import android.view.WindowManager
import android.view.animation.AccelerateInterpolator
import android.view.animation.DecelerateInterpolator
import androidx.core.animation.doOnEnd
import androidx.core.graphics.ColorUtils
import androidx.core.graphics.withSave
import io.github.thermedwolf.clippie.sync.CopySender
import io.github.thermedwolf.clippie.sync.DeviceLook
import io.github.thermedwolf.clippie.ui.DeviceDrawing
import kotlin.math.min

/**
 * Shows that a copy came from another device, as CopyArrival.qml does on the desktop:
 * a card with that device slides out of the edge handle and then merges back into it.
 * For a friend's device the card also has its name.
 */
class CopyArrival(private val context: Context, private val colors: HandleColors) {
    private val windows = context.getSystemService(WindowManager::class.java)
    private val density = context.resources.displayMetrics.density
    private val card = CardView(context)
    private var animation: AnimatorSet? = null

    /** [handle] is where the edge handle is now. False when it does not show. */
    fun show(from: CopySender, handle: WindowManager.LayoutParams, isOnLeft: Boolean): Boolean {
        cancel()
        val isSeen = context.getSystemService(PowerManager::class.java).isInteractive
        if (!isSeen || !ValueAnimator.areAnimatorsEnabled() || !Settings.canDrawOverlays(context))
            return false
        card.look = from.look
        card.setName(from.friendName.orEmpty())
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
        return true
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
        ((EdgeHandle.STRIP_WIDTH + GAP + card.fullWidth) * density).toInt(), handle.height,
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
        private val paint = Paint(Paint.ANTI_ALIAS_FLAG)
        private val picture = DeviceDrawing(colors.line, colors.screen, ownAccent = colors.accent)
        private val namePaint = TextPaint(Paint.ANTI_ALIAS_FLAG).apply {
            color = colors.line
            // In dp like the rest, and as large as the user has text. The canvas is scaled by the density.
            textSize = min(NAME_SIZE * context.resources.configuration.fontScale, MOST_NAME_SIZE)
        }
        private var name = ""
        var fullWidth = CARD_WIDTH.toFloat()
            private set
        var look = DeviceLook()
        var isOnLeft = false

        fun setName(friend: String) {
            val room = NAMED_WIDTH - 2 * PADDING - DeviceDrawing.WIDTH - GAP
            name = TextUtils.ellipsize(friend, namePaint, room, TextUtils.TruncateAt.END).toString()
            fullWidth = if (name.isEmpty()) CARD_WIDTH.toFloat() else 2 * PADDING + contentWidth
        }

        private val contentWidth get() = DeviceDrawing.WIDTH + if (name.isEmpty()) 0f else GAP + namePaint.measureText(name)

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
            val cardWidth = between(EdgeHandle.STRIP_WIDTH - 1f, fullWidth)
            val cardHeight = between(2 * middle - 2f, CARD_HEIGHT.toFloat())
            drawCard(canvas, right - cardWidth, middle - cardHeight / 2, cardWidth, cardHeight)
            drawContent(canvas, right - cardWidth / 2, middle)
        }

        private fun drawCard(canvas: Canvas, left: Float, top: Float, width: Float, height: Float) {
            val radius = min(CARD_RADIUS, min(width, height) / 2)
            paint.color = colors.accent
            canvas.drawRoundRect(left, top, left + width, top + height, radius, radius, paint)
            paint.color = ColorUtils.blendARGB(colors.accent, colors.card, out)
            val inner = radius - BORDER
            canvas.drawRoundRect(left + BORDER, top + BORDER, left + width - BORDER, top + height - BORDER, inner, inner, paint)
        }

        private fun drawContent(canvas: Canvas, centreX: Float, centreY: Float) = canvas.withSave {
            translate(centreX, centreY)
            scale(if (isOnLeft) -out else out, out) // Mirrored back, or its bar would be on the other side.
            translate(-contentWidth / 2, -DeviceDrawing.HEIGHT / 2f)
            saveLayerAlpha(0f, 0f, contentWidth, DeviceDrawing.HEIGHT.toFloat(), (out * out * 255).toInt())
            picture.draw(this, look)
            val baseline = (DeviceDrawing.HEIGHT - namePaint.ascent() - namePaint.descent()) / 2
            drawText(name, DeviceDrawing.WIDTH + GAP.toFloat(), baseline, namePaint)
            restore()
        }
    }

    // The same sizes and times as in Tokens.qml.
    private companion object {
        const val CARD_WIDTH = 72
        const val NAMED_WIDTH = 240
        const val CARD_HEIGHT = 48
        const val PADDING = 16f
        const val NAME_SIZE = 14f
        /** What still fits in the height of the card. */
        const val MOST_NAME_SIZE = 24f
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
