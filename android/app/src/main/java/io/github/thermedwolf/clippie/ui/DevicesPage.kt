package io.github.thermedwolf.clippie.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.LiveRegionMode
import androidx.compose.ui.semantics.liveRegion
import androidx.compose.ui.semantics.semantics
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.github.thermedwolf.clippie.Choices
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.AskedDevice
import io.github.thermedwolf.clippie.sync.DeviceFinder
import io.github.thermedwolf.clippie.sync.DeviceStatus
import io.github.thermedwolf.clippie.sync.DeviceSync
import io.github.thermedwolf.clippie.sync.SyncProblem
import io.github.thermedwolf.clippie.sync.SyncState
import io.github.thermedwolf.clippie.sync.YourDevice

/** The user's own devices, and the ones on the network that can be added. */
@Composable
fun DevicesPage(clippie: Clippie, modifier: Modifier) {
    val state by clippie.sync.state.collectAsStateWithLifecycle()
    val choices by clippie.preferences.choices.collectAsStateWithLifecycle()
    LaunchedEffect(Unit) { clippie.sync.search() }

    CardPage(modifier) {
        YourDevices(clippie, state, choices)
        SettingsCard(stringResource(R.string.on_your_network)) { Network(clippie, state, choices) }
    }
}

@Composable
private fun YourDevices(clippie: Clippie, state: SyncState, choices: Choices) =
    SettingsCard(stringResource(R.string.your_devices)) {
        Explanation(stringResource(if (state.yours.isEmpty()) R.string.no_devices else R.string.devices_explained))
        for (device in state.yours) {
            YourDeviceRows(device, choices.sharesPrivate, clippie.sync)
            RowDivider()
        }
        if (state.yours.isNotEmpty() && choices.receivesInBackground)
            NotificationHint(clippie)
        if (state.yours.isNotEmpty())
            SwitchRow(stringResource(R.string.share_private), choices.sharesPrivate, stringResource(R.string.share_private_explained)) { on ->
                clippie.preferences.change { it.copy(sharesPrivate = on) }
            }
        if (state.yours.isNotEmpty())
            SwitchRow(stringResource(R.string.share_files), choices.sharesFiles, stringResource(R.string.share_files_explained)) { on ->
                clippie.preferences.change { it.copy(sharesFiles = on) }
            }
    }

@Composable
private fun Network(clippie: Clippie, state: SyncState, choices: Choices) {
    val canSearch = state.problem?.kind != SyncProblem.Kind.NO_KEY
    if (canSearch)
        NearbyDevices(state, clippie.sync)
    state.problem?.let { Problem(it) }
    if (canSearch)
        OutlinedButton(
            clippie.sync::search, Modifier.padding(horizontal = Space.large, vertical = Space.small),
            enabled = !state.isSearching && state.asked == null,
        ) { Text(stringResource(R.string.search_again)) }
    RowDivider()
    SwitchRow(stringResource(R.string.discoverable), choices.isDiscoverable) { on ->
        clippie.preferences.change { it.copy(isDiscoverable = on) }
    }
}

@Composable
private fun YourDeviceRows(device: YourDevice, sharesPrivate: Boolean, sync: DeviceSync) {
    var isRemoving by rememberSaveable(device.id) { mutableStateOf(false) }
    val status = when {
        !device.sync -> R.string.sync_off
        device.status == DeviceStatus.TURNED_OFF_THERE -> R.string.sync_off_there
        device.status == DeviceStatus.CONNECTED -> R.string.connected
        else -> R.string.not_connected
    }
    val isConnected = device.sync && device.status == DeviceStatus.CONNECTED
    SwitchRow(device.name, device.sync, stringResource(status), picture = { DevicePicture(device.look, isConnected) }) {
        sync.setSync(device.id, it)
    }
    if (sharesPrivate)
        SwitchRow(stringResource(R.string.private_too), device.sharesPrivate, isEnabled = device.sync) {
            sync.setSharesPrivate(device.id, it)
        }
    TextButton({ isRemoving = true }, Modifier.padding(horizontal = Space.small)) {
        Text(stringResource(R.string.remove_device, device.name))
    }
    // Asks once more, since adding it again needs both devices.
    if (isRemoving)
        AlertDialog(
            onDismissRequest = { isRemoving = false },
            title = { Text(stringResource(R.string.remove_question, device.name)) },
            text = { Text(stringResource(R.string.remove_explained)) },
            confirmButton = { TextButton({ sync.remove(device.id) }) { Text(stringResource(R.string.remove)) } },
            dismissButton = { TextButton({ isRemoving = false }) { Text(stringResource(R.string.cancel)) } },
        )
}

@Composable
private fun NearbyDevices(state: SyncState, sync: DeviceSync) {
    // The asked one also shows when it is no longer listed.
    val asked = state.asked
    if (asked != null)
        AskedDeviceRows(asked, sync)
    for (device in state.nearby.filter { it.id != asked?.id })
        ActionRow(
            device.name, action = stringResource(R.string.add), isEnabled = asked == null,
            picture = { DevicePicture(device.look, isLit = device.look.accent.isNotEmpty()) },
        ) { sync.add(device.id) }
    if (state.nearby.isEmpty() && asked == null)
        Explanation(
            if (state.isSearching) stringResource(R.string.searching)
            else stringResource(R.string.none_found, DeviceFinder.PORT.toString()),
        )
}

@Composable
private fun AskedDeviceRows(asked: AskedDevice, sync: DeviceSync) = Column(
    Modifier.fillMaxWidth().padding(horizontal = Space.large, vertical = Space.small), Arrangement.spacedBy(Space.small),
) {
    val touches = remember(asked.id) { CoveredTouches() }
    Row(horizontalArrangement = Arrangement.spacedBy(Space.large), verticalAlignment = Alignment.CenterVertically) {
        DevicePicture(asked.look, isLit = asked.look.accent.isNotEmpty())
        Text(asked.name, style = MaterialTheme.typography.bodyLarge)
    }
    val text = when {
        asked.code.isEmpty() -> stringResource(R.string.connecting)
        asked.isConfirming -> stringResource(R.string.compare_code, asked.name, asked.code)
        else -> stringResource(R.string.accept_there, asked.name, asked.code)
    }
    Text(text, Modifier.semantics { liveRegion = LiveRegionMode.Polite })
    FlowRow(horizontalArrangement = Arrangement.spacedBy(Space.small)) {
        if (asked.isConfirming)
            Button({ touches.unlessCovered(sync::confirmAdding) }, touches.watch) { Text(stringResource(R.string.confirm_adding)) }
        OutlinedButton(sync::cancelAdding) { Text(stringResource(R.string.cancel)) }
    }
    if (touches.hasRefused && asked.isConfirming)
        Warning(stringResource(R.string.screen_covered))
}

@Composable
private fun Problem(problem: SyncProblem) {
    val text = when (problem.kind) {
        SyncProblem.Kind.DID_NOT_ANSWER -> stringResource(R.string.did_not_answer, problem.name)
        SyncProblem.Kind.DID_NOT_ACCEPT -> stringResource(R.string.did_not_accept, problem.name)
        SyncProblem.Kind.NOT_REACHED -> stringResource(R.string.not_reached, problem.name)
        SyncProblem.Kind.NO_NETWORK -> stringResource(R.string.no_network)
        SyncProblem.Kind.NO_KEY -> stringResource(R.string.no_key)
        SyncProblem.Kind.NOT_SAVED -> stringResource(R.string.devices_not_saved)
    }
    Warning(text, Modifier.padding(horizontal = Space.large, vertical = Space.small))
}

@Composable
fun Warning(text: String, modifier: Modifier = Modifier) = Text(
    "⚠ $text", modifier.semantics { liveRegion = LiveRegionMode.Polite }, color = MaterialTheme.colorScheme.error,
)
