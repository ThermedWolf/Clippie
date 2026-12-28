package io.github.thermedwolf.clippie.ui

import androidx.compose.material3.ColorScheme
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.lerp
import androidx.compose.ui.graphics.luminance

private val COLOR = Regex("#[0-9A-F]{6}")

/** What WCAG asks for normal text. */
private const val READABLE = 4.5f
private const val STEPS = 20

/** "#RRGGBB" for a color the user typed, or null when it is not one. */
fun normalizedColor(text: String) = text.trim().uppercase().takeIf(COLOR::matches)

/** Null for an empty text, which means to follow the phone. */
fun colorOf(hex: String) = normalizedColor(hex)?.let { Color(0xFF000000 or it.drop(1).toLong(16)) }

fun contrast(a: Color, b: Color): Float {
    val (dark, light) = listOf(a.luminance(), b.luminance()).sorted()
    return (light + 0.05f) / (dark + 0.05f)
}

/** Black or white, whichever is easier to read on it. */
fun textOn(background: Color) = if (contrast(Color.Black, background) > contrast(Color.White, background)) Color.Black else Color.White

/** This color, or the closest one towards [text] that is readable on all [backgrounds]. */
fun Color.readableOn(backgrounds: List<Color>, text: Color): Color =
    (0..STEPS).map { lerp(this, text, it / STEPS.toFloat()) }
        .firstOrNull { color -> backgrounds.all { contrast(color, it) >= READABLE } } ?: text

/** Everything that follows from one background, in the same steps as Tokens.qml. */
class Shades(val background: Color, val text: Color, val card: Color, val mutedText: Color, val border: Color, val track: Color)

fun shadesOf(background: Color): Shades {
    val text = textOn(background)
    // On a middle grey, a card would come too close to the text on it.
    val card = (7 downTo 0).map { lerp(background, text, it / 100f) }.firstOrNull { contrast(it, text) >= READABLE } ?: background
    return Shades(
        background, text, card,
        mutedText = lerp(background, text, 0.75f).readableOn(listOf(background, card), text),
        border = lerp(background, text, 0.22f),
        track = lerp(background, text, 0.14f),
    )
}

/** This scheme with the user's own colors on top. Without any, it stays as it is. */
fun ColorScheme.withChoices(background: Color?, accent: Color?): ColorScheme {
    val onBackground = if (background != null) withBackground(shadesOf(background)) else this
    // Also on a chosen background, the phone's own accent has to stay readable.
    return if (background != null || accent != null) onBackground.withAccent(accent ?: primary) else this
}

private fun ColorScheme.withBackground(shades: Shades) = copy(
    background = shades.background, onBackground = shades.text,
    surface = shades.background, onSurface = shades.text,
    surfaceVariant = shades.track, onSurfaceVariant = shades.mutedText,
    surfaceDim = shades.background, surfaceBright = shades.card,
    surfaceContainerLowest = shades.background, surfaceContainerLow = shades.card, surfaceContainer = shades.card,
    surfaceContainerHigh = shades.card, surfaceContainerHighest = shades.track,
    outline = shades.mutedText, outlineVariant = shades.border,
    inverseSurface = shades.text, inverseOnSurface = textOn(shades.text),
    error = error.readableOn(listOf(shades.card), shades.text),
)

private fun ColorScheme.withAccent(accent: Color): ColorScheme {
    val main = accent.readableOn(listOf(surface, surfaceContainerHigh), onSurface)
    val container = lerp(surfaceContainerHigh, main, 0.25f)
    val onContainer = onSurface.readableOn(listOf(container), textOn(container))
    return copy(
        primary = main, onPrimary = textOn(main), primaryContainer = container, onPrimaryContainer = onContainer,
        secondary = main, onSecondary = textOn(main), secondaryContainer = container, onSecondaryContainer = onContainer,
        tertiary = main, onTertiary = textOn(main), tertiaryContainer = container, onTertiaryContainer = onContainer,
        surfaceTint = main, inversePrimary = accent.readableOn(listOf(inverseSurface), inverseOnSurface),
    )
}
