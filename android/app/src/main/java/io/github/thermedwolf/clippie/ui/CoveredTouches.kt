package io.github.thermedwolf.clippie.ui

import android.view.MotionEvent
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.ExperimentalComposeUiApi
import androidx.compose.ui.Modifier
import androidx.compose.ui.input.pointer.motionEventSpy

/**
 * Keeps another app from drawing over a question and making the user tap "Accept".
 * From Android 12 on MainActivity hides such windows; before that they can only be noticed.
 */
class CoveredTouches {
    /** A tap was refused, and the user has to know why. */
    var hasRefused by mutableStateOf(false)
        private set
    private var isCovered = false

    /** For the button itself. A second finger counts as well, so every touch is looked at. */
    @OptIn(ExperimentalComposeUiApi::class)
    val watch = Modifier.motionEventSpy { touch ->
        val isNew = touch.actionMasked == MotionEvent.ACTION_DOWN || touch.actionMasked == MotionEvent.ACTION_POINTER_DOWN
        isCovered = touch.flags and COVERED != 0 || (isCovered && !isNew)
    }

    fun unlessCovered(action: () -> Unit) {
        hasRefused = isCovered
        isCovered = false // A screen reader clicks without a touch, and must not be refused for an old one.
        if (!hasRefused)
            action()
    }

    private companion object {
        const val COVERED = MotionEvent.FLAG_WINDOW_IS_OBSCURED or MotionEvent.FLAG_WINDOW_IS_PARTIALLY_OBSCURED
    }
}
