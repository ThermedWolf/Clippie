package io.github.thermedwolf.clippie.quick

import android.app.Activity
import android.content.Intent
import android.net.Uri
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.core.content.IntentCompat
import androidx.lifecycle.lifecycleScope
import io.github.thermedwolf.clippie.SaveResult
import io.github.thermedwolf.clippie.clippie
import io.github.thermedwolf.clippie.ui.ClippieTheme
import io.github.thermedwolf.clippie.ui.ReadingDialog
import kotlinx.coroutines.launch

private fun Activity.finishWith(result: SaveResult) {
    Toast.makeText(applicationContext, result.message, Toast.LENGTH_LONG).show()
    finish()
}

/** What another app shared; anything else in it is ignored. */
internal fun Intent.sharedAddresses(): List<Uri> = when (action) {
    Intent.ACTION_SEND -> listOfNotNull(IntentCompat.getParcelableExtra(this, Intent.EXTRA_STREAM, Uri::class.java))
    Intent.ACTION_SEND_MULTIPLE -> IntentCompat.getParcelableArrayListExtra(this, Intent.EXTRA_STREAM, Uri::class.java).orEmpty().filterNotNull()
    else -> emptyList()
}

/** The text another app shared, or that was selected there. */
internal fun Intent.sharedText(): String {
    val extra = when (action) {
        Intent.ACTION_PROCESS_TEXT -> Intent.EXTRA_PROCESS_TEXT
        Intent.ACTION_SEND -> Intent.EXTRA_TEXT
        else -> null
    }
    return extra?.let(::getCharSequenceExtra)?.toString().orEmpty()
}

/** An app that shares a text may add a picture of it, as browsers do with a link. Then the text is what counts. */
internal fun isSharedText(type: String?, text: CharSequence?) = type == "text/plain" && !text.isNullOrBlank()

/** Waits here until everything is read: Android takes the permission for that away once this screen closes. */
private fun ComponentActivity.saveWith(save: suspend () -> SaveResult) {
    setContent { ClippieTheme { ReadingDialog(onCancel = ::finish) } }
    lifecycleScope.launch { finishWith(save()) }
}

/** Clippie in the menu of selected text, and in the share menu for texts and images. */
class SaveActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val addresses = intent.sharedAddresses()
        if (addresses.isNotEmpty() && !isSharedText(intent.type, intent.getCharSequenceExtra(Intent.EXTRA_TEXT))) {
            saveWith { clippie.save(addresses) }
            return
        }
        finishWith(clippie.save(intent.sharedText()))
    }
}

/** Sends files as they are to the user's devices, also a photo that [SaveActivity] would make smaller. */
class SendFilesActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        saveWith { clippie.sendFiles(intent.sharedAddresses()) }
    }
}

/** Saves what is on the clipboard. Android only lets it look once this screen, though empty, has the focus. */
class SaveClipboardActivity : ComponentActivity() {
    private var hasLooked = false

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus || hasLooked)
            return
        hasLooked = true
        val copy = clippie.clipboard.read()
        if (copy == null || copy.addresses.isEmpty())
            lifecycleScope.launch { finishWith(clippie.save(copy)) }
        else
            saveWith { clippie.save(copy) }
    }
}
