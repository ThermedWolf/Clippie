package io.github.thermedwolf.clippie.ui

import android.content.Context
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.lazy.LazyColumn
import androidx.compose.foundation.lazy.items
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.produceState
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.res.stringResource
import io.github.thermedwolf.clippie.R
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

private val licenseFiles = listOf("NOTICE", "LICENSE", "Apache-2.0.txt")
private val emptyLines = Regex("\\n\\s*\\n")

/** A button that shows what Clippie and the code in it may be used under. */
@Composable
fun LicensesButton(modifier: Modifier = Modifier) {
    var isShown by rememberSaveable { mutableStateOf(false) }
    TextButton({ isShown = true }, modifier) { Text(stringResource(R.string.licenses)) }
    if (isShown)
        LicensesDialog { isShown = false }
}

@Composable
private fun LicensesDialog(onClose: () -> Unit) {
    val context = LocalContext.current
    val paragraphs by produceState(emptyList<String>()) {
        value = withContext(Dispatchers.IO) { readLicenses(context) }
    }
    AlertDialog(
        onDismissRequest = onClose,
        title = { Text(stringResource(R.string.licenses)) },
        // By paragraph, so a long license is only laid out as far as it is read.
        text = {
            LazyColumn(verticalArrangement = Arrangement.spacedBy(Space.small)) {
                items(paragraphs) { Text(it, style = MaterialTheme.typography.bodySmall) }
            }
        },
        confirmButton = { TextButton(onClose) { Text(stringResource(R.string.close)) } },
    )
}

private fun readLicenses(context: Context) = licenseFiles.flatMap { name ->
    context.assets.open("licenses/$name").bufferedReader().use { it.readText() }.split(emptyLines)
}
