package io.github.thermedwolf.clippie.ui

import android.text.format.DateUtils
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.HistoryState

private const val PREVIEW_LINES = 3

/** The saved copies, newest first. [tapLabel] says what a tap does, for screen readers. */
@Composable
fun ClipList(state: HistoryState, tapLabel: String, onTap: (Clip) -> Unit, modifier: Modifier = Modifier) {
    val clips = state.clips ?: return // Read within a moment; a placeholder would only flash.
    if (state.hasProblem)
        Text(
            stringResource(R.string.history_problem),
            modifier.fillMaxWidth().padding(Space.large),
            color = MaterialTheme.colorScheme.error,
        )
    else if (clips.isEmpty())
        Text(stringResource(R.string.history_empty), modifier.fillMaxWidth().padding(Space.large))
    else
        Clips(clips, tapLabel, onTap, modifier)
}

@Composable
private fun Clips(clips: List<Clip>, tapLabel: String, onTap: (Clip) -> Unit, modifier: Modifier) {
    val list = rememberLazyListState()
    // A new copy appears at the top, so show it, unless the user is reading further down.
    LaunchedEffect(clips.first().id) {
        if (list.firstVisibleItemIndex <= 1)
            list.scrollToItem(0)
    }
    LazyColumn(
        modifier.fillMaxSize(), list, PaddingValues(Space.large, Space.small),
        verticalArrangement = Arrangement.spacedBy(Space.small),
    ) {
        items(clips, key = { it.id }) { clip -> ClipCard(clip, tapLabel) { onTap(clip) } }
    }
}

@Composable
private fun ClipCard(clip: Clip, tapLabel: String, onTap: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    Card(
        Modifier.fillMaxWidth().clip(MaterialTheme.shapes.medium).clickable(onClickLabel = tapLabel, onClick = onTap),
        colors = CardDefaults.cardColors(colors.surfaceContainerHigh),
        border = BorderStroke(1.dp, colors.outlineVariant),
    ) {
        Column(Modifier.heightIn(min = 56.dp).padding(Space.medium), Arrangement.spacedBy(4.dp)) {
            Text(clip.preview, maxLines = PREVIEW_LINES, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyLarge)
            Text(copiedLabel(clip.copiedAt), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
        }
    }
}

/** The time for today, the date for earlier. */
@Composable
private fun copiedLabel(moment: Long): String {
    val format = if (DateUtils.isToday(moment)) DateUtils.FORMAT_SHOW_TIME else DateUtils.FORMAT_SHOW_DATE
    return DateUtils.formatDateTime(LocalContext.current, moment, format)
}
