package io.github.thermedwolf.clippie.ui

import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.selection.toggleable
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Surface
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.unit.dp

private val rowHeight = 56.dp

/** A page of cards that scrolls. */
@Composable
fun CardPage(modifier: Modifier, content: @Composable ColumnScope.() -> Unit) =
    Column(modifier.verticalScroll(rememberScrollState()).padding(Space.large), Arrangement.spacedBy(Space.large), content = content)

/** Settings that belong together. Put a [RowDivider] between its rows. */
@Composable
fun SettingsCard(title: String, content: @Composable ColumnScope.() -> Unit) = Surface(
    Modifier.fillMaxWidth(), MaterialTheme.shapes.large, MaterialTheme.colorScheme.surfaceContainerLow,
    border = BorderStroke(1.dp, MaterialTheme.colorScheme.outlineVariant),
) {
    Column(Modifier.padding(vertical = Space.small)) {
        Text(
            title, Modifier.padding(horizontal = Space.large, vertical = Space.small).semantics { heading() },
            style = MaterialTheme.typography.titleMedium,
        )
        content()
    }
}

@Composable
fun RowDivider() = HorizontalDivider(Modifier.padding(horizontal = Space.large))

@Composable
fun Explanation(text: String, modifier: Modifier = Modifier) = Text(
    text, modifier.padding(horizontal = Space.large, vertical = Space.small),
    style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant,
)

@Composable
private fun Label(title: String, detail: String?, modifier: Modifier) = Column(modifier) {
    Text(title, style = MaterialTheme.typography.bodyLarge)
    if (detail != null)
        Text(detail, style = MaterialTheme.typography.bodyMedium, color = MaterialTheme.colorScheme.onSurfaceVariant)
}

/** The whole row is the switch. */
@Composable
fun SwitchRow(
    title: String, isOn: Boolean, detail: String? = null, isEnabled: Boolean = true,
    picture: @Composable () -> Unit = {}, onChange: (Boolean) -> Unit,
) = Row(
    Modifier.fillMaxWidth().toggleable(isOn, enabled = isEnabled, role = Role.Switch, onValueChange = onChange).heightIn(min = rowHeight)
        .padding(horizontal = Space.large, vertical = Space.small),
    Arrangement.spacedBy(Space.large), Alignment.CenterVertically,
) {
    picture()
    Label(title, detail, Modifier.weight(1f))
    Switch(isOn, onCheckedChange = null, enabled = isEnabled)
}

/** Without an [action] it only tells something. */
@Composable
fun ActionRow(
    title: String, detail: String? = null, action: String? = null, isEnabled: Boolean = true,
    picture: @Composable () -> Unit = {}, onAction: () -> Unit = {},
) = Row(
    Modifier.fillMaxWidth().heightIn(min = rowHeight).padding(horizontal = Space.large, vertical = Space.small),
    Arrangement.spacedBy(Space.large), Alignment.CenterVertically,
) {
    picture()
    Label(title, detail, Modifier.weight(1f))
    if (action != null)
        OutlinedButton(onAction, enabled = isEnabled) { Text(action) }
}
