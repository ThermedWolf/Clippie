package io.github.thermedwolf.clippie.quick

import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.material3.ExperimentalMaterial3Api
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.ModalBottomSheet
import androidx.compose.material3.OutlinedButton
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.heading
import androidx.compose.ui.semantics.semantics
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import androidx.lifecycle.lifecycleScope
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.clippie
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.ui.ClipList
import io.github.thermedwolf.clippie.ui.ClippieTheme
import io.github.thermedwolf.clippie.ui.SaveNewCopyOnFocus
import io.github.thermedwolf.clippie.ui.Space
import io.github.thermedwolf.clippie.ui.sendingToFriend
import kotlinx.coroutines.launch

/** The history over the app the user is in, from the edge handle, the tile or the notification. */
class HistorySheetActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent { ClippieTheme { HistorySheet() } }
    }

    @OptIn(ExperimentalMaterial3Api::class)
    @Composable
    private fun HistorySheet() {
        val history by clippie.history.state.collectAsStateWithLifecycle()
        ModalBottomSheet(onDismissRequest = ::finish) {
            SaveNewCopyOnFocus(clippie)
            Row(Modifier.fillMaxWidth().padding(horizontal = Space.large), verticalAlignment = Alignment.CenterVertically) {
                Text(
                    stringResource(R.string.history), Modifier.weight(1f).semantics { heading() },
                    style = MaterialTheme.typography.titleLarge,
                )
                OutlinedButton(::saveClipboard) { Text(stringResource(R.string.save_clipboard)) }
            }
            val send = sendingToFriend(clippie) { message ->
                say(message)
                finish()
            }
            ClipList(
                history, clippie.history::preview, tapLabel = stringResource(R.string.copy_again), onTap = ::copy,
                onShare = { shareCopy(this@HistorySheetActivity, it) }, onSend = send,
            )
        }
    }

    private fun saveClipboard() {
        val copy = clippie.clipboard.read() // Now, while this screen may look.
        lifecycleScope.launch { say(clippie.save(copy).message) }
    }

    private fun copy(clip: Clip) {
        lifecycleScope.launch {
            say(if (clippie.copyAgain(clip)) R.string.copied else R.string.not_copied)
            finish()
        }
    }

    private fun say(message: Int) = say(getString(message))

    private fun say(message: String) = Toast.makeText(applicationContext, message, Toast.LENGTH_SHORT).show()
}
