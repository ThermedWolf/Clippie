package io.github.thermedwolf.clippie.ui

import androidx.annotation.StringRes
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.material3.FilterChip
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedTextField
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.focus.onFocusChanged
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.contentDescription
import androidx.compose.ui.semantics.semantics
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
    Preset(R.string.color_charcoal, "#1F2430"), Preset(R.string.color_navy, "#14284B"), Preset(R.string.color_forest, "#1B3A2F"),
    Preset(R.string.color_plum, "#43233F"), Preset(R.string.color_white, "#FFFFFF"),
)
private val accents = listOf(
    Preset(R.string.color_blue, "#4C8DFF"), Preset(R.string.color_green, "#3FB97F"), Preset(R.string.color_yellow, "#F2C230"),
    Preset(R.string.color_orange, "#F08A3C"), Preset(R.string.color_pink, "#E85D9E"),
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
    Text(stringResource(title), style = MaterialTheme.typography.bodyLarge)
    FlowRow(Modifier.selectableGroup(), Arrangement.spacedBy(Space.small), itemVerticalAlignment = Alignment.CenterVertically) {
        FilterChip(value.isEmpty(), { onPick("") }, { Text(stringResource(R.string.follow_phone)) })
        for (preset in presets)
            Swatch(preset, preset.color == value) { onPick(preset.color) }
    }
    CustomColor(value, onPick)
}

@Composable
private fun Swatch(preset: Preset, isChosen: Boolean, onPick: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val color = colorOf(preset.color) ?: return
    val name = stringResource(preset.name)
    val touches = remember { MutableInteractionSource() }
    val isFocused by touches.collectIsFocusedAsState()
    val ring = if (isFocused) colors.onSurface else if (isChosen) colors.primary else Color.Transparent
    Box(
        Modifier.size(48.dp).selectable(isChosen, touches, indication = null, role = Role.RadioButton, onClick = onPick)
            .semantics { contentDescription = name }.border(2.dp, ring, CircleShape),
        Alignment.Center,
    ) {
        Box(Modifier.size(36.dp).background(color, CircleShape).border(1.dp, colors.onSurfaceVariant, CircleShape), Alignment.Center) {
            // A second sign besides the ring, for when the colors are close.
            if (isChosen)
                Text("✓", color = textOn(color))
        }
    }
}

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
