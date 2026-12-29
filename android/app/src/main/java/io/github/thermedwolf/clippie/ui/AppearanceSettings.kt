package io.github.thermedwolf.clippie.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.DropdownMenuItem
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.ExposedDropdownMenuAnchorType
import androidx.compose.material3.ExposedDropdownMenuBox
import androidx.compose.material3.ExposedDropdownMenuDefaults
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.semantics.selected
import androidx.compose.ui.text.input.ImeAction
import androidx.compose.ui.text.input.KeyboardCapitalization
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.unit.dp
import io.github.thermedwolf.clippie.Choices
import io.github.thermedwolf.clippie.Preferences
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.normalizedColor

private class Preset(@StringRes val name: Int, val color: String)

// The same as in AppearanceSettings.qml, so all devices of a user can match.
private val backgrounds = listOf(
    Preset(R.string.color_charcoal, "#1F2430"), Preset(R.string.color_black, "#000000"),
    Preset(R.string.color_graphite, "#2B2B2E"), Preset(R.string.color_slate, "#2F3B4C"),
    Preset(R.string.color_navy, "#14284B"), Preset(R.string.color_teal, "#0F3D44"),
    Preset(R.string.color_forest, "#1B3A2F"), Preset(R.string.color_olive, "#34381C"),
    Preset(R.string.color_coffee, "#3B2A20"), Preset(R.string.color_burgundy, "#4A1C2A"),
    Preset(R.string.color_plum, "#43233F"), Preset(R.string.color_sand, "#EFE6D2"),
    Preset(R.string.color_silver, "#E4E7EC"), Preset(R.string.color_white, "#FFFFFF"),
)
private val accents = listOf(
    Preset(R.string.color_blue, "#4C8DFF"), Preset(R.string.color_sky, "#38BDF8"),
    Preset(R.string.color_teal, "#2DD4BF"), Preset(R.string.color_green, "#3FB97F"),
    Preset(R.string.color_lime, "#A3E635"), Preset(R.string.color_yellow, "#F2C230"),
    Preset(R.string.color_orange, "#F08A3C"), Preset(R.string.color_coral, "#FF6F61"),
    Preset(R.string.color_red, "#E5484D"), Preset(R.string.color_pink, "#E85D9E"),
    Preset(R.string.color_purple, "#A970F0"), Preset(R.string.color_indigo, "#7C83FF"),
)

@Composable
fun AppearanceSettings(preferences: Preferences, choices: Choices) = SettingsCard(stringResource(R.string.colors)) {
    ColorChoice(R.string.background_color, choices.backgroundColor, backgrounds) { color ->
        preferences.change { it.copy(backgroundColor = color) }
    }
    RowDivider()
    ColorChoice(R.string.accent_color, choices.accentColor, accents) { color ->
        preferences.change { it.copy(accentColor = color) }
    }
}

/** Picks a color: the phone's (an empty [value]), a ready-made one, or any "#RRGGBB". */
@Composable
private fun ColorChoice(@StringRes title: Int, value: String, presets: List<Preset>, onPick: (String) -> Unit) = Column(
    Modifier.fillMaxWidth().padding(horizontal = Space.large, vertical = Space.medium), Arrangement.spacedBy(Space.small),
) {
    ColorDropdown(title, value, presets, onPick)
    CustomColor(value, onPick)
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
private fun ColorDropdown(@StringRes title: Int, value: String, presets: List<Preset>, onPick: (String) -> Unit) {
    var isOpen by remember { mutableStateOf(false) }
    val followPhone = stringResource(R.string.follow_phone)
    val name = when {
        value.isEmpty() -> followPhone
        else -> stringResource(presets.firstOrNull { it.color == value }?.name ?: R.string.custom_color)
    }
    ExposedDropdownMenuBox(isOpen, { isOpen = it }) {
        OutlinedTextField(
            name, {},
            Modifier.fillMaxWidth().menuAnchor(ExposedDropdownMenuAnchorType.PrimaryNotEditable),
            readOnly = true, singleLine = true,
            label = { Text(stringResource(title)) },
            leadingIcon = colorOf(value)?.let { color -> ({ ColorDot(color) }) },
            trailingIcon = { ExposedDropdownMenuDefaults.TrailingIcon(isOpen) },
        )
        ExposedDropdownMenu(isOpen, { isOpen = false }) {
            val pick = { color: String ->
                isOpen = false
                onPick(color)
            }
            ColorItem(followPhone, null, value.isEmpty()) { pick("") }
            for (preset in presets)
                ColorItem(stringResource(preset.name), colorOf(preset.color), preset.color == value) { pick(preset.color) }
        }
    }
}

@Composable
private fun ColorItem(name: String, color: Color?, isChosen: Boolean, onPick: () -> Unit) = DropdownMenuItem(
    text = { Text(name) },
    onClick = onPick,
    modifier = Modifier.semantics { selected = isChosen },
    leadingIcon = { if (color != null) ColorDot(color) },
    trailingIcon = if (isChosen) ({ Text("✓") }) else null,
)

@Composable
private fun ColorDot(color: Color) =
    Box(Modifier.size(24.dp).background(color, CircleShape).border(1.dp, MaterialTheme.colorScheme.onSurfaceVariant, CircleShape))

@Composable
private fun CustomColor(value: String, onPick: (String) -> Unit) {
    var text by rememberSaveable(value) { mutableStateOf(value) }
    var hadFocus by remember { mutableStateOf(false) }
    var isWrong by remember(value) { mutableStateOf(false) }
    OutlinedTextField(
        text,
        { typed ->
            text = typed.take(LONGEST_COLOR)
            isWrong = false
            normalizedColor(text)?.let(onPick)
        },
        // Not while the user is still typing.
        Modifier.fillMaxWidth().onFocusChanged {
            if (hadFocus && !it.isFocused) {
                isWrong = text.isNotEmpty() && normalizedColor(text) == null
                if (text.isEmpty())
                    onPick("")
            }
            hadFocus = it.isFocused
        },
        label = { Text(stringResource(R.string.custom_color)) },
        placeholder = { Text("#RRGGBB") },
        supportingText = if (isWrong) ({ Text(stringResource(R.string.color_wrong)) }) else null,
        isError = isWrong,
        singleLine = true,
        keyboardOptions = KeyboardOptions(KeyboardCapitalization.Characters, autoCorrectEnabled = false, KeyboardType.Ascii, ImeAction.Done),
    )
}

private const val LONGEST_COLOR = 7
