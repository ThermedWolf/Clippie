package io.github.thermedwolf.clippie.ui

import android.view.MotionEvent
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.pointerInteropFilter

private const val COVERED = MotionEvent.FLAG_WINDOW_IS_OBSCURED or MotionEvent.FLAG_WINDOW_IS_PARTIALLY_OBSCURED

/**
 * Keeps another app from drawing over a question and making the user tap "Accept".
 * From Android 12 on MainActivity hides such windows; before that they can only be noticed.
 */
@OptIn(ExperimentalComposeUiApi::class)
fun Modifier.ignoreCoveredTouches(onIgnored: () -> Unit) = pointerInteropFilter { touch ->
    val isCovered = touch.flags and COVERED != 0
    if (isCovered && touch.actionMasked == MotionEvent.ACTION_DOWN)
        onIgnored()
    isCovered // Taken here, it does not reach the button.
}
