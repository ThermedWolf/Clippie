package io.github.thermedwolf.clippie.ui

import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.ui.platform.LocalUriHandler
import androidx.compose.ui.res.stringResource
import io.github.thermedwolf.clippie.R

private const val STORE_PAGE = "https://play.google.com/store/apps/details?id=io.github.thermedwolf.clippie"

/** Tells someone with an app from elsewhere that updates now come from Google Play. */
@Composable
fun MovedDialog(onClose: () -> Unit) {
    val links = LocalUriHandler.current
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text(stringResource(R.string.moved_title)) },
        text = { Text(stringResource(R.string.moved_explained)) },
        confirmButton = {
            TextButton({
                onClose()
                runCatching { links.openUri(STORE_PAGE) } // No app can open a web page.
            }) { Text(stringResource(R.string.open_google_play)) }
        },
        dismissButton = { TextButton(onClose) { Text(stringResource(R.string.not_now)) } },
    )
}
