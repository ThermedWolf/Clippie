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
import io.github.thermedwolf.clippie.sync.DeviceKind

/**
 * A small drawing of a device with Clippie's bar at the top of its screen, the same as
 * DevicePicture.qml. An unknown kind is only a screen. Sizes are in dp.
 */
class DeviceDrawing(private val line: Int, private val screen: Int, private val bar: Int) {
    private val paint = Paint(Paint.ANTI_ALIAS_FLAG)

    fun draw(canvas: Canvas, kind: DeviceKind) {
        when (kind) {
            DeviceKind.PHONE -> drawScreen(canvas, top = 0f, width = 18f, height = 32f, radius = 5f, barWidth = 6f)
            DeviceKind.LAPTOP -> {
                drawScreen(canvas, top = 3f, width = 32f, height = 22f)
                drawCentred(canvas, top = 26f, width = 40f, height = 3f, radius = 1.5f, line) // The keyboard.
            }
            DeviceKind.DESKTOP -> {
                drawScreen(canvas, top = 0f, width = 38f, height = 24f)
                drawCentred(canvas, top = 24f, width = 4f, height = 6f, radius = 0f, line)
                drawCentred(canvas, top = 30f, width = 16f, height = 2f, radius = 1f, line)
            }
            DeviceKind.UNKNOWN -> drawScreen(canvas, top = 4f, width = 38f, height = 24f)
        }
    }

    private fun drawScreen(canvas: Canvas, top: Float, width: Float, height: Float, radius: Float = 3f, barWidth: Float = 12f) {
        drawCentred(canvas, top, width, height, radius, line)
        drawCentred(canvas, top + BORDER, width - 2 * BORDER, height - 2 * BORDER, radius - BORDER, screen)
        drawCentred(canvas, top + 4f, barWidth, height = 3f, radius = 1.5f, bar)
    }

    private fun drawCentred(canvas: Canvas, top: Float, width: Float, height: Float, radius: Float, color: Int) {
        paint.color = color
        val left = (WIDTH - width) / 2
        canvas.drawRoundRect(left, top, left + width, top + height, radius, radius, paint)
    }

    companion object {
        const val WIDTH = 40
        const val HEIGHT = 32
        private const val BORDER = 2f
    }
}

/** The bar in it [isLit] while the device is connected. */
@Composable
fun DevicePicture(kind: DeviceKind, isLit: Boolean = false) {
    val colors = MaterialTheme.colorScheme
    val name = stringResource(nameOf(kind))
    val drawing = DeviceDrawing(
        line = colors.onSurfaceVariant.toArgb(), screen = colors.surfaceContainerHigh.toArgb(),
        bar = (if (isLit) colors.primary else colors.outlineVariant).toArgb(),
    )
    Canvas(
        Modifier.size(DeviceDrawing.WIDTH.dp, DeviceDrawing.HEIGHT.dp).semantics {
            contentDescription = name
            role = Role.Image
        },
    ) {
        drawIntoCanvas { canvas ->
            canvas.nativeCanvas.withScale(density, density) { drawing.draw(this, kind) }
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
