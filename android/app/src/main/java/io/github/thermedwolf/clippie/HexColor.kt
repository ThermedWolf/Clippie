package io.github.thermedwolf.clippie

import java.util.Locale

private val COLOR = Regex("#[0-9A-F]{6}")

/** "#RRGGBB" in capitals, or null when the text is not such a color. */
fun normalizedColor(text: String) = text.trim().uppercase().takeIf(COLOR::matches)

/** "#RRGGBB" of a color as Android keeps it. */
fun hexOf(color: Int) = "#%06X".format(Locale.ROOT, color and 0xFFFFFF)
