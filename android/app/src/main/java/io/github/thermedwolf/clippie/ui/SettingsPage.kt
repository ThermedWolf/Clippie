package io.github.thermedwolf.clippie.ui

import android.app.StatusBarManager
import android.content.ComponentName
import android.content.Context
import android.content.Intent
import android.graphics.drawable.Icon
import android.os.Build
import android.provider.Settings
import androidx.annotation.DrawableRes
import androidx.annotation.RequiresApi
import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.github.thermedwolf.clippie.Choices
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.quick.HistoryTile
import io.github.thermedwolf.clippie.quick.SaveTile

private enum class Group(@StringRes override val title: Int, @DrawableRes override val icon: Int) : Tab {
    COPYING(R.string.copying, R.drawable.ic_copies),
    PASTING(R.string.pasting, R.drawable.ic_keyboard),
    APPEARANCE(R.string.appearance, R.drawable.ic_appearance),
}

@Composable
fun SettingsPage(clippie: Clippie, modifier: Modifier) {
    var group by rememberSaveable { mutableStateOf(Group.COPYING) }
    val choices by clippie.preferences.choices.collectAsStateWithLifecycle()

    Column(modifier) {
        ChipTabs(Group.entries, group, Modifier.padding(horizontal = Space.large)) { group = it }
        // Each group starts at its top.
        key(group) {
            CardPage(Modifier.weight(1f)) {
                when (group) {
                    Group.COPYING -> CopyingSettings(clippie, choices)
                    Group.PASTING -> PastingSettings(clippie, choices)
                    Group.APPEARANCE -> AppearanceSettings(clippie.preferences, choices)
                }
                Explanation(stringResource(R.string.installed_version, clippie.updates.installedVersion()))
                LicensesButton(Modifier.padding(horizontal = Space.small))
            }
        }
    }
}

@Composable
private fun CopyingSettings(clippie: Clippie, choices: Choices) {
    SettingsCard(stringResource(R.string.saving)) {
        Explanation(stringResource(R.string.saving_explained))
        WatcherRow()
        RowDivider()
        TileRow(R.string.save_clipboard, R.string.save_tile_explained, SaveTile::class.java, R.drawable.ic_copies)
    }
    SettingsCard(stringResource(R.string.receiving)) {
        SwitchRow(stringResource(R.string.receive_background), choices.receivesInBackground, stringResource(R.string.receive_background_explained)) { on ->
            clippie.preferences.change { it.copy(receivesInBackground = on) }
        }
        if (choices.receivesInBackground || choices.showsEdgeHandle)
            NotificationHint(clippie)
    }
}

@Composable
private fun PastingSettings(clippie: Clippie, choices: Choices) = SettingsCard(stringResource(R.string.pasting)) {
    val context = LocalContext.current
    val isKeyboardOn = rememberCheckedOnReturn { isKeyboardOn(context) }
    ActionRow(
        stringResource(R.string.keyboard_name),
        stringResource(if (isKeyboardOn) R.string.keyboard_on else R.string.keyboard_explained),
        stringResource(if (isKeyboardOn) R.string.change else R.string.turn_on),
    ) { context.startActivity(Intent(Settings.ACTION_INPUT_METHOD_SETTINGS)) }
    RowDivider()
    TileRow(R.string.history_tile, R.string.history_tile_explained, HistoryTile::class.java, R.drawable.ic_history)
    RowDivider()
    HandleSwitch(clippie, choices.showsEdgeHandle)
}

/** Only the user can turn this on, in Android's settings, so first tell what it can see. */
@Composable
private fun WatcherRow() {
    val context = LocalContext.current
    val isOn = rememberCheckedOnReturn { isWatcherOn(context) }
    var isExplaining by rememberSaveable { mutableStateOf(false) }
    ActionRow(
        stringResource(R.string.watcher_title),
        stringResource(if (isOn) R.string.watcher_on else R.string.watcher_explained),
        stringResource(if (isOn) R.string.change else R.string.turn_on),
    ) { if (isOn) openWatcherSettings(context) else isExplaining = true }
    if (isExplaining)
        PermissionDialog(
            stringResource(R.string.watcher_permission_title), stringResource(R.string.watcher_permission_explained),
            { isExplaining = false },
        ) { openWatcherSettings(context) }
}

/** Drawing over other apps needs a permission that Android only gives on a screen of its own. */
@Composable
private fun HandleSwitch(clippie: Clippie, isOn: Boolean) {
    val context = LocalContext.current
    val isAllowed = rememberCheckedOnReturn { Settings.canDrawOverlays(context) }
    var isExplaining by rememberSaveable { mutableStateOf(false) }
    val detail = if (isOn && !isAllowed) R.string.handle_not_allowed else R.string.handle_explained
    SwitchRow(stringResource(R.string.edge_handle), isOn && isAllowed, stringResource(detail)) { turnOn ->
        clippie.preferences.change { it.copy(showsEdgeHandle = turnOn) }
        isExplaining = turnOn && !isAllowed
    }
    if (isExplaining)
        PermissionDialog(
            stringResource(R.string.handle_permission_title), stringResource(R.string.handle_permission_explained),
            { isExplaining = false },
        ) { openOverlayPermission(context) }
}

/** Since Android 13 an app can offer its own tile; before, the user drags it there. */
@Composable
private fun TileRow(@StringRes title: Int, @StringRes detail: Int, tile: Class<*>, @DrawableRes icon: Int) {
    val context = LocalContext.current
    if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
        ActionRow(stringResource(title), stringResource(detail), stringResource(R.string.add_tile)) { offerTile(context, title, tile, icon) }
    else
        ActionRow(stringResource(title), stringResource(detail) + " " + stringResource(R.string.add_tile_yourself))
}

@RequiresApi(Build.VERSION_CODES.TIRAMISU)
private fun offerTile(context: Context, @StringRes title: Int, tile: Class<*>, @DrawableRes icon: Int) =
    context.getSystemService(StatusBarManager::class.java).requestAddTileService(
        ComponentName(context, tile), context.getString(title), Icon.createWithResource(context, icon), context.mainExecutor,
    ) {} // Android itself tells the user what happened.
