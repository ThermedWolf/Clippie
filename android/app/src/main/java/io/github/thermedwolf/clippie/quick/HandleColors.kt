package io.github.thermedwolf.clippie.quick

import android.content.Context
import androidx.compose.ui.graphics.toArgb
import io.github.thermedwolf.clippie.Choices
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.ui.colorOf
import io.github.thermedwolf.clippie.ui.shadesOf

/** The colors of the edge handle and of the card that slides out of it. */
class HandleColors(val accent: Int, val card: Int, val line: Int, val screen: Int) {
    companion object {
        /** Without a color of the user, ones that are readable over any app. */
        fun of(context: Context, choices: Choices): HandleColors {
            val accent = colorOf(choices.accentColor)?.toArgb() ?: context.getColor(R.color.handle)
            val shades = colorOf(choices.backgroundColor)?.let(::shadesOf)
                ?: return HandleColors(
                    accent, context.getColor(R.color.arrival_card), context.getColor(R.color.arrival_line), context.getColor(R.color.arrival_screen),
                )
            return HandleColors(accent, shades.background.toArgb(), shades.mutedText.toArgb(), shades.card.toArgb())
        }
    }
}
