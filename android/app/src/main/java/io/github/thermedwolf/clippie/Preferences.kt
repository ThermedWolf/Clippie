package io.github.thermedwolf.clippie

import android.content.Context
import android.content.SharedPreferences
import androidx.core.content.edit
import io.github.thermedwolf.clippie.sync.BarSide
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow

/** The user's choices. */
data class Choices(
    /** Whether copies from other devices also arrive while Clippie is closed. */
    val receivesInBackground: Boolean = true,
    val showsEdgeHandle: Boolean = false,
    /** Whether the edge handle is on the left side of the screen instead of the right. */
    val isHandleOnLeft: Boolean = false,
    /** Whether other devices on the network can see this one. */
    val isDiscoverable: Boolean = true,
    /** Whether passwords and other private copies go to the user's devices. */
    val sharesPrivate: Boolean = false,
    /** Whether files the user copies or shares with Clippie go to their devices. */
    val sharesFiles: Boolean = false,
    /** "#RRGGBB", or empty to follow the phone. */
    val backgroundColor: String = "",
    val accentColor: String = "",
) {
    /** The edge handle is the bar of a phone. Without it, the pictures show one at the top. */
    val barSide
        get() = when {
            !showsEdgeHandle -> BarSide.TOP
            isHandleOnLeft -> BarSide.LEFT
            else -> BarSide.RIGHT
        }
}

/** Saves each change at once. */
class Preferences(context: Context) {
    private val file: SharedPreferences = context.getSharedPreferences("clippie", Context.MODE_PRIVATE)
    private val current = MutableStateFlow(read())
    val choices: StateFlow<Choices> = current.asStateFlow()

    fun change(change: (Choices) -> Choices) {
        val next = change(current.value)
        file.edit {
            putBoolean(BACKGROUND, next.receivesInBackground)
            putBoolean(EDGE_HANDLE, next.showsEdgeHandle)
            putBoolean(HANDLE_ON_LEFT, next.isHandleOnLeft)
            putBoolean(DISCOVERABLE, next.isDiscoverable)
            putBoolean(SHARE_PRIVATE, next.sharesPrivate)
            putBoolean(SHARE_FILES, next.sharesFiles)
            putString(BACKGROUND_COLOR, next.backgroundColor)
            putString(ACCENT_COLOR, next.accentColor)
        }
        current.value = next
    }

    private fun read() = Choices().let {
        Choices(
            receivesInBackground = file.getBoolean(BACKGROUND, it.receivesInBackground),
            showsEdgeHandle = file.getBoolean(EDGE_HANDLE, it.showsEdgeHandle),
            isHandleOnLeft = file.getBoolean(HANDLE_ON_LEFT, it.isHandleOnLeft),
            isDiscoverable = file.getBoolean(DISCOVERABLE, it.isDiscoverable),
            sharesPrivate = file.getBoolean(SHARE_PRIVATE, it.sharesPrivate),
            sharesFiles = file.getBoolean(SHARE_FILES, it.sharesFiles),
            backgroundColor = file.getString(BACKGROUND_COLOR, null) ?: it.backgroundColor,
            accentColor = file.getString(ACCENT_COLOR, null) ?: it.accentColor,
        )
    }

    /** How far down the screen the edge handle is, from 0 to 1. */
    var handlePosition: Float
        get() = file.getFloat(HANDLE_POSITION, 0.35f)
        set(value) = file.edit { putFloat(HANDLE_POSITION, value) }

    /** When the copy was made that Clippie saw last, so it saves each one by itself only once. */
    var lastSeenCopy: Long
        get() = file.getLong(LAST_SEEN_COPY, 0)
        set(value) = file.edit { putLong(LAST_SEEN_COPY, value) }

    /** Whether the user answered if Clippie may save by itself what they copy. Asked once. */
    var hasAnsweredWatcher: Boolean
        get() = file.getBoolean(ANSWERED_WATCHER, false)
        set(value) = file.edit { putBoolean(ANSWERED_WATCHER, value) }

    /** When the user last answered whether to download an update. */
    var updateAnswered: Long
        get() = file.getLong(UPDATE_ANSWERED, 0)
        set(value) = file.edit { putLong(UPDATE_ANSWERED, value) }

    /** When the user last closed the notice that updates now come from Google Play. */
    var moveAnswered: Long
        get() = file.getLong(MOVE_ANSWERED, 0)
        set(value) = file.edit { putLong(MOVE_ANSWERED, value) }

    /** Until when the history is being cleared; 0 when it is not. Survives the app being stopped. */
    var clearedUntil: Long
        get() = file.getLong(CLEARED_UNTIL, 0)
        set(value) = file.edit(commit = true) { putLong(CLEARED_UNTIL, value) }

    private companion object {
        const val BACKGROUND = "background"
        const val EDGE_HANDLE = "edgeHandle"
        const val DISCOVERABLE = "discoverable"
        const val SHARE_PRIVATE = "sharePrivate"
        const val SHARE_FILES = "shareFiles"
        const val BACKGROUND_COLOR = "backgroundColor"
        const val ACCENT_COLOR = "accentColor"
        const val HANDLE_POSITION = "handlePosition"
        const val HANDLE_ON_LEFT = "handleOnLeft"
        const val LAST_SEEN_COPY = "lastSeenCopy"
        const val ANSWERED_WATCHER = "answeredWatcher"
        const val UPDATE_ANSWERED = "updateAnswered"
        const val MOVE_ANSWERED = "moveAnswered"
        const val CLEARED_UNTIL = "clearedUntil"
    }
}
