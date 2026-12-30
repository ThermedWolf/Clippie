package io.github.thermedwolf.clippie.keyboard

import android.app.KeyguardManager
import android.content.ClipDescription
import android.content.ClipboardManager
import android.inputmethodservice.InputMethodService
import android.view.KeyEvent
import android.view.View
import android.view.inputmethod.EditorInfo
import android.view.inputmethod.InputConnection
import android.view.inputmethod.InputContentInfo
import android.view.inputmethod.InputMethodManager
import android.widget.Toast
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.ComposeView
import androidx.lifecycle.Lifecycle
import androidx.lifecycle.LifecycleOwner
import androidx.lifecycle.LifecycleRegistry
import androidx.lifecycle.setViewTreeLifecycleOwner
import androidx.savedstate.SavedStateRegistryController
import androidx.savedstate.SavedStateRegistryOwner
import androidx.savedstate.setViewTreeSavedStateRegistryOwner
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.clippie
import io.github.thermedwolf.clippie.copies.CopyProvider
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.ClipContent
import io.github.thermedwolf.clippie.ui.ClippieTheme
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.launch

/**
 * A second keyboard with copies instead of letters: a tap types one into the app.
 * While it is the active keyboard, Android lets it see new copies, so it saves those.
 */
class ClippieKeyboard : InputMethodService() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.Main.immediate)
    private val owner = ViewOwner()
    private val copied = ClipboardManager.OnPrimaryClipChangedListener { clippie.saveNewCopy() }
    private var isLocked by mutableStateOf(false)

    override fun onCreate() {
        super.onCreate()
        owner.create()
        clippie.clipboard.manager.addPrimaryClipChangedListener(copied)
    }

    override fun onCreateInputView(): View {
        // Compose looks for these at the top of the window, which an activity normally sets.
        window.window?.decorView?.let {
            it.setViewTreeLifecycleOwner(owner)
            it.setViewTreeSavedStateRegistryOwner(owner)
        }
        return ComposeView(this).apply {
            setContent {
                ClippieTheme {
                    KeyboardPanel(clippie.history.state, clippie.history::preview, isLocked, ::type, ::backspace, ::pressEnter, ::switchBack)
                }
            }
        }
    }

    override fun onWindowShown() {
        super.onWindowShown()
        // Also asked for on the lock screen, where nobody may read the history.
        isLocked = getSystemService(KeyguardManager::class.java).isKeyguardLocked
        owner.moveTo(Lifecycle.State.RESUMED)
        clippie.saveNewCopy()
    }

    override fun onWindowHidden() {
        super.onWindowHidden()
        owner.moveTo(Lifecycle.State.CREATED)
    }

    // It would cover the very field that is being filled in.
    override fun onEvaluateFullscreenMode() = false

    private fun type(clip: Clip) {
        if (clip.content is ClipContent.Text)
            scope.launch { clippie.history.text(clip)?.let { currentInputConnection?.commitText(it, 1) } }
        else if (!insert(clip))
            scope.launch {
                val message = if (clippie.copyAgain(clip)) R.string.field_takes_no_files else R.string.not_copied
                Toast.makeText(this@ClippieKeyboard, message, Toast.LENGTH_LONG).show()
            }
    }

    /** False when the field takes only text, or not this kind of file. */
    private fun insert(clip: Clip): Boolean {
        val addresses = CopyProvider.addressesOf(this, clip)
        val connection = currentInputConnection
        val taken = currentInputEditorInfo?.contentMimeTypes.orEmpty()
        val isTaken = connection != null && addresses.isNotEmpty() && addresses.all { address ->
            taken.any { ClipDescription.compareMimeTypes(CopyProvider.typeOf(address.lastPathSegment.orEmpty()), it) }
        }
        return isTaken && addresses.all {
            val description = CopyProvider.clipDataOf("Clippie", listOf(it)).description
            connection.commitContent(InputContentInfo(it, description), InputConnection.INPUT_CONTENT_GRANT_READ_URI_PERMISSION, null)
        }
    }

    // As a key, so it also removes a selection or a whole emoji.
    private fun backspace() = sendDownUpKeyEvents(KeyEvent.KEYCODE_DEL)

    private fun pressEnter() {
        val options = currentInputEditorInfo?.imeOptions ?: 0
        val action = options and EditorInfo.IME_MASK_ACTION
        val hasAction = action != EditorInfo.IME_ACTION_NONE && action != EditorInfo.IME_ACTION_UNSPECIFIED
        if (hasAction && options and EditorInfo.IME_FLAG_NO_ENTER_ACTION == 0)
            currentInputConnection?.performEditorAction(action)
        else
            sendDownUpKeyEvents(KeyEvent.KEYCODE_ENTER)
    }

    private fun switchBack() {
        if (!switchToPreviousInputMethod())
            getSystemService(InputMethodManager::class.java).showInputMethodPicker()
    }

    override fun onDestroy() {
        clippie.clipboard.manager.removePrimaryClipChangedListener(copied)
        owner.moveTo(Lifecycle.State.DESTROYED)
        scope.cancel()
        super.onDestroy()
    }

    private class ViewOwner : LifecycleOwner, SavedStateRegistryOwner {
        private val registry = LifecycleRegistry(this)
        private val savedState = SavedStateRegistryController.create(this)
        override val lifecycle: Lifecycle get() = registry
        override val savedStateRegistry get() = savedState.savedStateRegistry

        fun create() {
            savedState.performRestore(null)
            moveTo(Lifecycle.State.CREATED)
        }

        fun moveTo(state: Lifecycle.State) {
            registry.currentState = state
        }
    }
}
