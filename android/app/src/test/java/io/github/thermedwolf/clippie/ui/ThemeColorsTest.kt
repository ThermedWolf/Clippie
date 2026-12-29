package io.github.thermedwolf.clippie.ui

import androidx.compose.material3.darkColorScheme
import androidx.compose.material3.lightColorScheme
import androidx.compose.ui.graphics.Color
import io.github.thermedwolf.clippie.normalizedColor
import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Assert.assertSame
import org.junit.Assert.assertTrue
import org.junit.Test

class ThemeColorsTest {
    @Test
    fun readsOnlyWholeColors() {
        assertEquals("#12AB34", normalizedColor(" #12ab34"))
        assertEquals(Color(0xFF12AB34), colorOf("#12AB34"))
        for (wrong in listOf("", "red", "#12AB3", "#12AB345", "12AB34", "#12AB3G"))
            assertNull(wrong, colorOf(wrong))
    }

    @Test
    fun withoutChoicesTheColorsOfThePhoneStay() {
        val phone = lightColorScheme()
        assertSame(phone, phone.withChoices(null, null))
    }

    @Test
    fun everyChoiceStaysReadable() {
        // Also grey, and accents that look like the background.
        val colors = listOf("#1F2430", "#14284B", "#43233F", "#FFFFFF", "#000000", "#808080", "#F2C230", "#4C8DFF", "#767676").map { colorOf(it)!! }
        for (background in colors + null)
            for (accent in colors + null)
                for (phone in listOf(lightColorScheme(), darkColorScheme()))
                    with(phone.withChoices(background, accent)) {
                        val pairs = mapOf(
                            "text" to (onSurface to surface), "card" to (onSurface to surfaceContainerHigh),
                            "muted" to (onSurfaceVariant to surfaceContainerLow), "muted tab" to (onSurfaceVariant to surface),
                            "accent" to (primary to surface), "accent on a card" to (primary to surfaceContainerHigh),
                            "button" to (onPrimary to primary), "chip" to (onSecondaryContainer to secondaryContainer),
                            "message" to (inverseOnSurface to inverseSurface), "message button" to (inversePrimary to inverseSurface),
                            "error" to (error to surfaceContainerLow),
                        )
                        for ((what, pair) in pairs)
                            assertTrue("$what: ${contrast(pair.first, pair.second)} for $background and $accent", contrast(pair.first, pair.second) >= 4.49f)
                    }
    }

    @Test
    fun aReadableAccentIsUsedAsItIs() {
        val yellow = colorOf("#F2C230")!!
        assertEquals(yellow, darkColorScheme().withChoices(colorOf("#1F2430"), yellow).primary)
    }
}
