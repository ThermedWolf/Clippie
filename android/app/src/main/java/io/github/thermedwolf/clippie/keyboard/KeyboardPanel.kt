package io.github.thermedwolf.clippie.keyboard

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.WindowInsets
import androidx.compose.foundation.layout.WindowInsetsSides
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.only
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.systemBars
import androidx.compose.foundation.layout.windowInsetsPadding
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.HistoryState
import io.github.thermedwolf.clippie.ui.ClipList
import io.github.thermedwolf.clippie.ui.Space
import kotlinx.coroutines.flow.StateFlow

@Composable
fun KeyboardPanel(
    history: StateFlow<HistoryState>,
    preview: suspend (Clip) -> ByteArray?,
    isLocked: Boolean,
    onType: (Clip) -> Unit,
    onBackspace: () -> Unit,
    onEnter: () -> Unit,
    onSwitchBack: () -> Unit,
) {
    val state by history.collectAsStateWithLifecycle()
    Surface(color = MaterialTheme.colorScheme.surfaceContainer) {
        // The system bars, since Android draws a bar of its own below a keyboard, higher than usual.
        Column(Modifier.fillMaxWidth().windowInsetsPadding(WindowInsets.systemBars.only(WindowInsetsSides.Bottom))) {
            // As tall as an ordinary keyboard, so the app does not jump when switching.
            Box(Modifier.fillMaxWidth().height(232.dp), contentAlignment = Alignment.Center) {
                if (isLocked)
                    Text(stringResource(R.string.keyboard_locked), Modifier.padding(Space.large))
                else
                    ClipList(state, preview, tapLabel = stringResource(R.string.type_copy), onTap = onType)
            }
            Row(Modifier.fillMaxWidth().padding(horizontal = Space.small), Arrangement.Start, Alignment.CenterVertically) {
                TextButton(onSwitchBack) {
                    Icon(painterResource(R.drawable.ic_keyboard), null, Modifier.padding(end = Space.small))
                    Text(stringResource(R.string.switch_back))
                }
                Spacer(Modifier.weight(1f))
                IconButton(onBackspace) { Icon(painterResource(R.drawable.ic_backspace), stringResource(R.string.backspace)) }
                IconButton(onEnter) { Icon(painterResource(R.drawable.ic_enter), stringResource(R.string.enter)) }
            }
        }
    }
}
