package io.github.thermedwolf.clippie.ui

import android.graphics.BitmapFactory
import android.text.format.DateUtils
import android.text.format.Formatter
import androidx.annotation.DrawableRes
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.Image
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.PaddingValues
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.lazy.rememberLazyListState
import androidx.compose.material3.Card
import androidx.compose.material3.CardDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.produceState
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap
import androidx.compose.ui.layout.ContentScale
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.ClipContent
import io.github.thermedwolf.clippie.history.HistoryState
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private const val PREVIEW_LINES = 3
private val pictureHeight = 120.dp

/**
 * The saved copies, newest first. [tapLabel] says what a tap does, for screen readers. Images
 * and files get a button for [onShare], when there is one, and every copy one for [onSend].
 */
@Composable
fun ClipList(
    state: HistoryState, preview: suspend (Clip) -> ByteArray?, tapLabel: String, onTap: (Clip) -> Unit,
    modifier: Modifier = Modifier, onShare: ((Clip) -> Unit)? = null, onSend: ((Clip) -> Unit)? = null,
) {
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
        Clips(clips, modifier) { ClipCard(it, preview, tapLabel, onShare, onSend) { onTap(it) } }
}

@Composable
private fun Clips(clips: List<Clip>, modifier: Modifier, card: @Composable (Clip) -> Unit) {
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
        items(clips, key = { it.id }) { card(it) }
    }
}

@Composable
private fun ClipCard(
    clip: Clip, preview: suspend (Clip) -> ByteArray?, tapLabel: String, onShare: ((Clip) -> Unit)?, onSend: ((Clip) -> Unit)?,
    onTap: () -> Unit,
) {
    val colors = MaterialTheme.colorScheme
    Card(
        Modifier.fillMaxWidth().clip(MaterialTheme.shapes.medium).clickable(onClickLabel = tapLabel, onClick = onTap),
        colors = CardDefaults.cardColors(colors.surfaceContainerHigh),
        border = BorderStroke(1.dp, colors.outlineVariant),
    ) {
        Column(Modifier.heightIn(min = 56.dp).padding(Space.medium), Arrangement.spacedBy(4.dp)) {
            when (clip.content) {
                is ClipContent.Text -> Preview(clip.preview)
                is ClipContent.Image -> Picture(clip, preview)
                is ClipContent.Files -> Preview(clip.preview, R.drawable.ic_file)
            }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(detailOf(clip), Modifier.weight(1f), style = MaterialTheme.typography.bodySmall, color = colors.onSurfaceVariant)
                if (onShare != null && clip.content !is ClipContent.Text)
                    IconButton({ onShare(clip) }) { Icon(painterResource(R.drawable.ic_share), stringResource(R.string.share_copy)) }
                if (onSend != null)
                    IconButton({ onSend(clip) }) { Icon(painterResource(R.drawable.ic_send), stringResource(R.string.send_to_friend)) }
            }
        }
    }
}

@Composable
private fun Preview(text: String, @DrawableRes icon: Int? = null) =
    Row(horizontalArrangement = Arrangement.spacedBy(Space.small)) {
        if (icon != null)
            Icon(painterResource(icon), null)
        Text(text, maxLines = PREVIEW_LINES, overflow = TextOverflow.Ellipsis, style = MaterialTheme.typography.bodyLarge)
    }

/** Read once its card is on screen. Its place is there before that, so the list does not jump. */
@Composable
private fun Picture(clip: Clip, preview: suspend (Clip) -> ByteArray?) {
    val picture by produceState<ImageBitmap?>(null, clip.id) {
        val png = preview(clip)
        value = withContext(Dispatchers.Default) { png?.let { BitmapFactory.decodeByteArray(it, 0, it.size) }?.asImageBitmap() }
    }
    val space = Modifier.fillMaxWidth().height(pictureHeight).clip(MaterialTheme.shapes.small)
    when (val shown = picture) {
        null -> Spacer(space)
        else -> Image(shown, stringResource(R.string.image), space, Alignment.CenterStart, ContentScale.Inside)
    }
}

/** When it was copied, and how large it is. */
@Composable
private fun detailOf(clip: Clip): String {
    val copied = copiedLabel(clip.copiedAt)
    val context = LocalContext.current
    return when (val content = clip.content) {
        is ClipContent.Text -> copied
        is ClipContent.Image -> stringResource(R.string.image_detail, copied, content.width, content.height)
        is ClipContent.Files -> stringResource(R.string.files_detail, copied, Formatter.formatShortFileSize(context, content.size))
    }
}

/** The time for today, the date for earlier. */
@Composable
private fun copiedLabel(moment: Long): String {
    val format = if (DateUtils.isToday(moment)) DateUtils.FORMAT_SHOW_TIME else DateUtils.FORMAT_SHOW_DATE
    return DateUtils.formatDateTime(LocalContext.current, moment, format)
}
