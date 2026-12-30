package io.github.thermedwolf.clippie.ui

import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Row
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.CircularProgressIndicator
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.res.stringResource
import io.github.thermedwolf.clippie.R
import kotlinx.coroutines.delay

private const val PATIENCE_MS = 500L

/** While another app hands over an image or files. */
@Composable
fun ReadingDialog(onCancel: () -> Unit) = WaitingDialog(stringResource(R.string.reading), onCancel)

/** For what is mostly done before this shows. */
@Composable
fun WaitingDialog(text: String, onCancel: () -> Unit) {
    var isSlow by remember { mutableStateOf(false) }
    LaunchedEffect(Unit) {
        delay(PATIENCE_MS)
        isSlow = true
    }
    if (isSlow)
        AlertDialog(
            onDismissRequest = onCancel,
            text = {
                Row(horizontalArrangement = Arrangement.spacedBy(Space.large), verticalAlignment = Alignment.CenterVertically) {
                    CircularProgressIndicator()
                    Text(text)
                }
            },
            confirmButton = { TextButton(onCancel) { Text(stringResource(R.string.cancel)) } },
        )
}
