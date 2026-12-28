package io.github.thermedwolf.clippie.quick

import android.app.Activity
import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import io.github.thermedwolf.clippie.SaveResult
import io.github.thermedwolf.clippie.clippie

private fun Activity.finishWith(result: SaveResult) {
    Toast.makeText(applicationContext, result.message, Toast.LENGTH_SHORT).show()
    finish()
}

/** Clippie in the menu of selected text, and in the share menu. Nothing is shown but the result. */
class SaveTextActivity : Activity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        val extra = when (intent.action) {
            Intent.ACTION_PROCESS_TEXT -> Intent.EXTRA_PROCESS_TEXT
            Intent.ACTION_SEND -> Intent.EXTRA_TEXT
            else -> null
        }
        finishWith(clippie.save(extra?.let(intent::getCharSequenceExtra)?.toString().orEmpty()))
    }
}

/** Saves what is on the clipboard. Android only lets it look once this screen, though empty, has the focus. */
class SaveClipboardActivity : Activity() {
    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus && !isFinishing)
            finishWith(clippie.save(clippie.clipboard.read()))
    }
}
