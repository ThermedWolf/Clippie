package io.github.thermedwolf.clippie.ui

import androidx.annotation.DrawableRes
import androidx.annotation.StringRes
import androidx.compose.animation.core.LinearEasing
import androidx.compose.animation.core.animate
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.BorderStroke
import androidx.compose.foundation.border
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.interaction.collectIsFocusedAsState
import androidx.compose.foundation.interaction.collectIsPressedAsState
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.navigationBarsPadding
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.IntrinsicSize
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.selection.selectable
import androidx.compose.foundation.selection.selectableGroup
import androidx.compose.material3.HorizontalDivider
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Surface
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.drawWithContent
import androidx.compose.ui.geometry.CornerRadius
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.graphicsLayer
import androidx.compose.ui.res.painterResource
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.semantics.role
import androidx.compose.ui.semantics.semantics
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextAlign
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.LayoutDirection
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp

/** A page to choose. */
interface Tab {
    @get:StringRes val title: Int
    @get:DrawableRes val icon: Int
}

private val barHeight = 64.dp
private val lineWidth = 32.dp
private val lineHeight = 4.dp
private const val SLIDE_MS = 440

/**
 * The pages at the bottom of the screen, in the style of aDash: an icon over a small
 * label, with one line at the top that slides to the chosen page.
 */
@Composable
fun <T : Tab> BottomTabs(tabs: List<T>, selected: T, onSelect: (T) -> Unit) = Surface {
    Column(Modifier.navigationBarsPadding()) {
        HorizontalDivider()
        Row(Modifier.fillMaxWidth().height(IntrinsicSize.Min).heightIn(min = barHeight).slidingLine(tabs.indexOf(selected), tabs.size).selectableGroup()) {
            for (tab in tabs)
                BottomTab(tab, tab == selected, Modifier.weight(1f)) { onSelect(tab) }
        }
    }
}

@Composable
private fun BottomTab(tab: Tab, isSelected: Boolean, modifier: Modifier, onSelect: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val touches = remember { MutableInteractionSource() }
    val isPressed by touches.collectIsPressedAsState()
    val isFocused by touches.collectIsFocusedAsState()
    val scale by animateFloatAsState(if (isPressed) 0.95f else 1f, label = "press")
    val color = if (isSelected) colors.primary else colors.onSurfaceVariant
    Column(
        modifier.fillMaxHeight().heightIn(min = barHeight)
            .selectable(isSelected, touches, indication = null, role = Role.Tab, onClick = onSelect)
            .focusRing(isFocused).graphicsLayer(scaleX = scale, scaleY = scale).padding(vertical = Space.small),
        Arrangement.spacedBy(4.dp, Alignment.CenterVertically), Alignment.CenterHorizontally,
    ) {
        Icon(painterResource(tab.icon), null, Modifier.size(24.dp), color)
        Text(
            stringResource(tab.title), color = color, fontSize = 10.sp, lineHeight = 14.sp, fontWeight = FontWeight.SemiBold,
            textAlign = TextAlign.Center, maxLines = 1, overflow = TextOverflow.Ellipsis,
        )
    }
}

/** For a keyboard, which has no other sign of where it is. */
@Composable
private fun Modifier.focusRing(isFocused: Boolean) =
    if (isFocused) border(2.dp, MaterialTheme.colorScheme.onSurface, MaterialTheme.shapes.medium) else this

/** Both ends of the line, counted in tabs. The front runs ahead and the back catches up. */
private class SlidingLine(place: Float) {
    var start by mutableFloatStateOf(place)
        private set
    var end by mutableFloatStateOf(place)
        private set

    suspend fun slideTo(place: Float) {
        val (oldStart, oldEnd) = start to end
        val goesForward = place > (oldStart + oldEnd) / 2
        // Jumps at once when the user turned off animations.
        animate(0f, 1f, animationSpec = tween(SLIDE_MS, easing = LinearEasing)) { time, _ ->
            val front = 1 - (1 - time) * (1 - time) * (1 - time) * (1 - time)
            val back = time * time * time
            start = oldStart + (place - oldStart) * if (goesForward) back else front
            end = oldEnd + (place - oldEnd) * if (goesForward) front else back
        }
    }
}

@Composable
private fun Modifier.slidingLine(selected: Int, count: Int): Modifier {
    val color = MaterialTheme.colorScheme.primary
    val line = remember { SlidingLine(selected.toFloat()) }
    LaunchedEffect(selected) { line.slideTo(selected.toFloat()) }
    return drawWithContent {
        drawContent()
        val tab = size.width / count
        val width = (line.end - line.start) * tab + lineWidth.toPx()
        val left = (line.start + 0.5f) * tab - lineWidth.toPx() / 2
        drawRoundRect(
            color, Offset(if (layoutDirection == LayoutDirection.Rtl) size.width - left - width else left, 0f),
            Size(width, lineHeight.toPx()), CornerRadius(lineHeight.toPx() / 2),
        )
    }
}

/** The parts of a page, as buttons that share one row. The icon goes above the name, so they fit a narrow screen. */
@Composable
fun <T : Tab> ChipTabs(tabs: List<T>, selected: T, modifier: Modifier = Modifier, onSelect: (T) -> Unit) = Row(
    modifier.fillMaxWidth().height(IntrinsicSize.Min).selectableGroup(), Arrangement.spacedBy(Space.small),
) {
    for (tab in tabs)
        ChipTab(tab, tab == selected, Modifier.weight(1f).fillMaxHeight()) { onSelect(tab) }
}

@Composable
private fun ChipTab(tab: Tab, isSelected: Boolean, modifier: Modifier, onSelect: () -> Unit) {
    val colors = MaterialTheme.colorScheme
    val touches = remember { MutableInteractionSource() }
    val isFocused by touches.collectIsFocusedAsState()
    Surface(
        isSelected, onSelect, modifier.semantics { role = Role.Tab }.heightIn(min = 48.dp).focusRing(isFocused),
        shape = MaterialTheme.shapes.medium, interactionSource = touches,
        color = if (isSelected) colors.primary else colors.surfaceContainerHigh,
        contentColor = if (isSelected) colors.onPrimary else colors.onSurface,
        border = BorderStroke(1.dp, if (isSelected) colors.primary else colors.outlineVariant),
    ) {
        Column(
            Modifier.padding(horizontal = Space.small, vertical = Space.small),
            Arrangement.spacedBy(Space.small, Alignment.CenterVertically), Alignment.CenterHorizontally,
        ) {
            Icon(painterResource(tab.icon), null, Modifier.size(16.dp))
            Text(stringResource(tab.title), fontSize = 14.sp, fontWeight = FontWeight.Bold, textAlign = TextAlign.Center)
        }
    }
}
