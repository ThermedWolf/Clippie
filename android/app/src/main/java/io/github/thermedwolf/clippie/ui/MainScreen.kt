package io.github.thermedwolf.clippie.ui

import androidx.activity.compose.BackHandler
import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.NavigationBar
import androidx.compose.material3.NavigationBarItem
import androidx.compose.material3.Scaffold
import androidx.compose.material3.SnackbarDuration
import androidx.compose.material3.SnackbarHost
import androidx.compose.material3.SnackbarHostState
import androidx.compose.material3.SnackbarResult
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.material3.TopAppBar
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.rememberCoroutineScope
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.PairingRequest
import io.github.thermedwolf.clippie.update.Release
import kotlinx.coroutines.launch

private enum class Page(@StringRes val title: Int, @DrawableRes val icon: Int) {
    HISTORY(R.string.history, R.drawable.ic_history),
    DEVICES(R.string.your_devices, R.drawable.ic_devices),
    SETTINGS(R.string.settings, R.drawable.ic_settings),
}

@OptIn(ExperimentalMaterial3Api::class)
@Composable
fun MainScreen(clippie: Clippie) {
    var page by rememberSaveable { mutableStateOf(Page.HISTORY) }
    val history by clippie.history.state.collectAsStateWithLifecycle()
    val devices by clippie.sync.state.collectAsStateWithLifecycle()
    val update by clippie.updates.offer.collectAsStateWithLifecycle()
    val messages = remember { SnackbarHostState() }
    val scope = rememberCoroutineScope()
    val resources = LocalResources.current
    SaveNewCopyOnFocus(clippie)
    BackHandler(page != Page.HISTORY) { page = Page.HISTORY }

    Scaffold(
        topBar = {
            TopAppBar(
                title = { Text(stringResource(page.title), Modifier.semantics { heading() }) },
                actions = {
                    if (page == Page.HISTORY && !history.clips.isNullOrEmpty())
                        IconButton(clippie.history::clear) {
                            Icon(painterResource(R.drawable.ic_delete), stringResource(R.string.clear_history))
                        }
                },
            )
        },
        bottomBar = {
            NavigationBar {
                for (each in Page.entries)
                    NavigationBarItem(
                        selected = page == each, onClick = { page = each },
                        icon = { Icon(painterResource(each.icon), null) }, label = { Text(stringResource(each.title)) },
                    )
            }
        },
        snackbarHost = { SnackbarHost(messages) },
    ) { padding ->
        val space = Modifier.padding(padding).fillMaxSize()
        when (page) {
            Page.HISTORY -> HistoryPage(clippie, messages, space)
            Page.DEVICES -> DevicesPage(clippie, space)
            Page.SETTINGS -> SettingsPage(clippie, space)
        }
    }
    OfferUndo(history.canUndoClear, messages, clippie.history::undoClear)
    val request = devices.request
    val release = update
    val context = LocalContext.current
    var isOfferingWatcher by rememberSaveable { mutableStateOf(!clippie.preferences.hasAnsweredWatcher && !isWatcherOn(context)) }
    // A device that asks goes first, because its request expires.
    if (request != null)
        RequestDialog(request, clippie.sync::acceptRequest, clippie.sync::declineRequest)
    else if (isOfferingWatcher)
        WatcherOffer {
            clippie.preferences.hasAnsweredWatcher = true
            isOfferingWatcher = false
        }
    else if (release != null)
        UpdateDialog(release, onNotNow = clippie.updates::notNow, onDownload = {
            val message = if (clippie.updates.download(release)) R.string.update_downloading else R.string.update_not_downloaded
            scope.launch { messages.showSnackbar(resources.getString(message), duration = SnackbarDuration.Long) }
        })
}

@Composable
private fun HistoryPage(clippie: Clippie, messages: SnackbarHostState, modifier: Modifier) {
    val history by clippie.history.state.collectAsStateWithLifecycle()
    val scope = rememberCoroutineScope()
    val resources = LocalResources.current
    ClipList(history, tapLabel = stringResource(R.string.copy_again), modifier = modifier, onTap = { clip ->
        scope.launch {
            val isCopied = clippie.copyAgain(clip)
            messages.currentSnackbarData?.dismiss()
            messages.showSnackbar(resources.getString(if (isCopied) R.string.copied else R.string.not_copied))
        }
    })
}

/** Stays as long as the clear can be undone; [History][io.github.thermedwolf.clippie.history.History] ends that. */
@Composable
private fun OfferUndo(canUndo: Boolean, messages: SnackbarHostState, onUndo: () -> Unit) {
    val text = stringResource(R.string.history_cleared)
    val undo = stringResource(R.string.undo)
    LaunchedEffect(canUndo) {
        if (canUndo && messages.showSnackbar(text, undo, duration = SnackbarDuration.Indefinite) == SnackbarResult.ActionPerformed)
            onUndo()
    }
}

/** The code guards against someone in between who poses as that device. */
@Composable
private fun RequestDialog(request: PairingRequest, onAccept: (String) -> Unit, onDecline: (String) -> Unit) {
    val touches = remember(request) { CoveredTouches() }
    AlertDialog(
        // Only the buttons answer, so a stray tap beside it does not refuse the device.
        onDismissRequest = {},
        title = { Text(stringResource(R.string.request_title, request.name)) },
        text = {
            Column(verticalArrangement = Arrangement.spacedBy(Space.small)) {
                Text(stringResource(R.string.request_code, request.name, request.code))
                if (touches.hasRefused)
                    Warning(stringResource(R.string.screen_covered))
            }
        },
        confirmButton = {
            TextButton({ touches.unlessCovered { onAccept(request.code) } }, touches.watch) {
                Text(stringResource(R.string.accept))
            }
        },
        dismissButton = { TextButton({ onDecline(request.code) }) { Text(stringResource(R.string.decline)) } },
    )
}

@Composable
private fun UpdateDialog(release: Release, onNotNow: () -> Unit, onDownload: () -> Unit) = AlertDialog(
    onDismissRequest = onNotNow,
    title = { Text(stringResource(R.string.update_title, release.version)) },
    text = { Text(stringResource(R.string.update_explained)) },
    confirmButton = { TextButton(onDownload) { Text(stringResource(R.string.download)) } },
    dismissButton = { TextButton(onNotNow) { Text(stringResource(R.string.not_now)) } },
)
