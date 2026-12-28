package io.github.thermedwolf.clippie.ui

import android.os.Build
import androidx.compose.foundation.isSystemInDarkTheme
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Shapes
import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.dynamicDarkColorScheme
import androidx.compose.material3.dynamicLightColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.getValue
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import io.github.thermedwolf.clippie.clippie

/** The same steps as Tokens.qml, with Android's larger touch sizes. */
object Space {
    val small = 8.dp
    val medium = 12.dp
    val large = 16.dp
    val section = 32.dp
}

// From the logo, for phones that have no colors of their own to follow.
private val lightColors = lightColorScheme(
    primary = Color(0xFF2563D9),
    onPrimary = Color.White,
    primaryContainer = Color(0xFFD9E6FF),
    onPrimaryContainer = Color(0xFF06255F),
    secondaryContainer = Color(0xFFD9E6FF),
    onSecondaryContainer = Color(0xFF06255F),
)
private val darkColors = darkColorScheme(
    primary = Color(0xFF9CC4FF),
    onPrimary = Color(0xFF06255F),
    primaryContainer = Color(0xFF1B469C),
    onPrimaryContainer = Color(0xFFD9E6FF),
    secondaryContainer = Color(0xFF1B469C),
    onSecondaryContainer = Color(0xFFD9E6FF),
)

// Clippie's own rounded look; radiusCard and radiusPanel in Tokens.qml.
private val shapes = Shapes(medium = RoundedCornerShape(12.dp), large = RoundedCornerShape(16.dp), extraLarge = RoundedCornerShape(24.dp))

/**
 * Follows the colors of the phone, as the desktop follows those of Omarchy or Windows,
 * except for what the user chose.
 */
@Composable
fun ClippieTheme(content: @Composable () -> Unit) {
    val context = LocalContext.current
    val choices by context.clippie.preferences.choices.collectAsState()
    val background = colorOf(choices.backgroundColor)
    val isDark = if (background != null) textOn(background) == Color.White else isSystemInDarkTheme()
    val colors = when {
        Build.VERSION.SDK_INT >= Build.VERSION_CODES.S -> if (isDark) dynamicDarkColorScheme(context) else dynamicLightColorScheme(context)
        isDark -> darkColors
        else -> lightColors
    }
    MaterialTheme(colors.withChoices(background, colorOf(choices.accentColor)), shapes = shapes, content = content)
}
