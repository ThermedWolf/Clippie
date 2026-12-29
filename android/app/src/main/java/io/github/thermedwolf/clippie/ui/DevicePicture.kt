package io.github.thermedwolf.clippie.ui

import android.graphics.Canvas
import android.graphics.Paint
import androidx.annotation.StringRes
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.layout.size
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.drawscope.drawIntoCanvas
import androidx.compose.ui.graphics.nativeCanvas
import androidx.compose.ui.graphics.toArgb
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp
import androidx.core.graphics.withScale
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.BarSide
import io.github.thermedwolf.clippie.sync.DeviceKind
import io.github.thermedwolf.clippie.sync.DeviceLook

/**
 * A small drawing of a device, with Clippie's bar where that device has it and in its
 * color, or [ownAccent] when it did not tell one. A phone always shows it at the top.
 * The same as DevicePicture.qml. An unknown kind is only a screen. Sizes are in dp.
 */
class DeviceDrawing(private val line: Int, private val screen: Int, private val ownAccent: Int) {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

    /** With [bar] in another color for a device that is away. */
    fun draw(canvas: Canvas, look: DeviceLook, bar: Int = colorOf(look.accent)?.toArgb() ?: ownAccent) {
        when (look.kind) {
            DeviceKind.PHONE -> drawScreen(canvas, BarSide.TOP, bar, top = 0f, width = 18f, height = 32f, radius = 5f, barWidth = 6f)
            DeviceKind.LAPTOP -> {
                drawScreen(canvas, look.barSide, bar, top = 3f, width = 32f, height = 22f)
                drawCentred(canvas, top = 26f, width = 40f, height = 3f, radius = 1.5f, line) // The keyboard.
            }
            DeviceKind.DESKTOP -> {
                drawScreen(canvas, look.barSide, bar, top = 0f, width = 38f, height = 24f)
                drawCentred(canvas, top = 24f, width = 4f, height = 6f, radius = 0f, line)
                drawCentred(canvas, top = 30f, width = 16f, height = 2f, radius = 1f, line)
            }
            DeviceKind.UNKNOWN -> drawScreen(canvas, look.barSide, bar, top = 4f, width = 38f, height = 24f)
        }
    }

    private fun drawScreen(
        canvas: Canvas, barSide: BarSide, bar: Int, top: Float, width: Float, height: Float, radius: Float = 3f, barWidth: Float = BAR_LENGTH,
    ) {
        drawCentred(canvas, top, width, height, radius, line)
        drawCentred(canvas, top + BORDER, width - 2 * BORDER, height - 2 * BORDER, radius - BORDER, screen)
        val barTop = top + (height - BAR_LENGTH) / 2
        val sideways = (width - BAR_THICKNESS) / 2 - BAR_GAP // From the middle of the screen.
        when (barSide) {
            BarSide.TOP -> drawCentred(canvas, top + BAR_GAP, barWidth, BAR_THICKNESS, BAR_THICKNESS / 2, bar)
            BarSide.BOTTOM -> drawCentred(canvas, top + height - BAR_GAP - BAR_THICKNESS, barWidth, BAR_THICKNESS, BAR_THICKNESS / 2, bar)
            BarSide.LEFT -> drawCentred(canvas, barTop, BAR_THICKNESS, BAR_LENGTH, BAR_THICKNESS / 2, bar, offset = -sideways)
            BarSide.RIGHT -> drawCentred(canvas, barTop, BAR_THICKNESS, BAR_LENGTH, BAR_THICKNESS / 2, bar, offset = sideways)
        }
    }

    private fun drawCentred(canvas: Canvas, top: Float, width: Float, height: Float, radius: Float, color: Int, offset: Float = 0f) {
        paint.color = color
        val left = (WIDTH - width) / 2 + offset
        canvas.drawRoundRect(left, top, left + width, top + height, radius, radius, paint)
    }

    companion object {
        const val WIDTH = 40
        const val HEIGHT = 32
        private const val BORDER = 2f
        private const val BAR_LENGTH = 12f
        private const val BAR_THICKNESS = 3f
        private const val BAR_GAP = 4f
    }
}

/** The bar in it is grey while the device is away, so not [isLit]. */
@Composable
fun DevicePicture(look: DeviceLook, isLit: Boolean = false) {
    val colors = MaterialTheme.colorScheme
    val name = stringResource(nameOf(look.kind))
    val drawing = DeviceDrawing(
        line = colors.onSurfaceVariant.toArgb(), screen = colors.surfaceContainerHigh.toArgb(),
        ownAccent = colors.primary.toArgb(),
    )
    Canvas(
        Modifier.size(DeviceDrawing.WIDTH.dp, DeviceDrawing.HEIGHT.dp).semantics {
            contentDescription = name
            role = Role.Image
        },
    ) {
        drawIntoCanvas { canvas ->
            canvas.nativeCanvas.withScale(density, density) {
                if (isLit) drawing.draw(this, look) else drawing.draw(this, look, bar = colors.outlineVariant.toArgb())
            }
        }
    }
}

@StringRes
private fun nameOf(kind: DeviceKind) = when (kind) {
    DeviceKind.PHONE -> R.string.kind_phone
    DeviceKind.LAPTOP -> R.string.kind_laptop
    DeviceKind.DESKTOP -> R.string.kind_desktop
    DeviceKind.UNKNOWN -> R.string.kind_unknown
}
