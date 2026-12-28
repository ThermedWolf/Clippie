package io.github.thermedwolf.clippie.ui

import android.Manifest
import android.accessibilityservice.AccessibilityServiceInfo
import android.app.NotificationManager
import android.content.Context
import android.content.Intent
import android.net.Uri
import android.os.Build
import android.provider.Settings
import android.view.accessibility.AccessibilityManager
import android.view.inputmethod.InputMethodManager
import androidx.activity.compose.LocalActivity
import androidx.activity.compose.rememberLauncherForActivityResult
import androidx.activity.result.contract.ActivityResultContracts
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.window.DialogProperties
import androidx.lifecycle.compose.LifecycleResumeEffect
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.background.CopyWatcher

/** Asks [check] again each time the user comes back, for instance from Android's settings. */
@Composable
fun rememberCheckedOnReturn(check: () -> Boolean): Boolean {
    var result by remember { mutableStateOf(check()) }
    LifecycleResumeEffect(Unit) {
        result = check()
        onPauseOrDispose {}
    }
    return result
}

fun isKeyboardOn(context: Context) =
    context.getSystemService(InputMethodManager::class.java).enabledInputMethodList.any { it.packageName == context.packageName }

/** Whether the user turned on [CopyWatcher] in Android's settings. */
fun isWatcherOn(context: Context) =
    context.getSystemService(AccessibilityManager::class.java)
        .getEnabledAccessibilityServiceList(AccessibilityServiceInfo.FEEDBACK_ALL_MASK)
        .any { it.resolveInfo.serviceInfo.packageName == context.packageName }

/** Saves what was copied in another app. Android lets Clippie look once this screen has the focus. */
@Composable
fun SaveNewCopyOnFocus(clippie: Clippie) {
    val hasFocus = LocalWindowInfo.current.isWindowFocused
    LaunchedEffect(hasFocus) {
        if (hasFocus)
            clippie.saveNewCopy()
    }
}

fun openOverlayPermission(context: Context) = context.startActivity(
    Intent(Settings.ACTION_MANAGE_OVERLAY_PERMISSION, Uri.fromParts("package", context.packageName, null)),
)

fun openWatcherSettings(context: Context) = context.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS))

/** Tells what a permission is for, before Android's own screen for it opens. */
@Composable
fun PermissionDialog(
    title: String, text: String, onClose: () -> Unit, properties: DialogProperties = DialogProperties(), onContinue: () -> Unit,
) = AlertDialog(
    onDismissRequest = onClose,
    title = { Text(title) },
    text = { Text(text, Modifier.verticalScroll(rememberScrollState())) },
    confirmButton = {
        TextButton({
            onClose()
            onContinue()
        }) { Text(stringResource(R.string.open_settings)) }
    },
    dismissButton = { TextButton(onClose) { Text(stringResource(R.string.not_now)) } },
    properties = properties,
)

/** Asked once, at the first start: few people would find this in the settings by themselves. */
@Composable
fun WatcherOffer(onAnswered: () -> Unit) {
    val context = LocalContext.current
    PermissionDialog(
        stringResource(R.string.watcher_offer_title),
        stringResource(R.string.watcher_offer_explained) + "\n\n" + stringResource(R.string.watcher_permission_explained),
        onAnswered,
        // It does not come back, so a stray tap beside it is no answer.
        DialogProperties(dismissOnClickOutside = false),
    ) { openWatcherSettings(context) }
}

/** Shown while the notification that belongs to receiving in the background is not allowed. */
@Composable
fun NotificationHint(clippie: Clippie) {
    val context = LocalContext.current
    val activity = LocalActivity.current
    val isAllowed = rememberCheckedOnReturn { context.getSystemService(NotificationManager::class.java).areNotificationsEnabled() }
    val ask = rememberLauncherForActivityResult(ActivityResultContracts.RequestPermission()) { isGranted ->
        val willNotAskAgain = Build.VERSION.SDK_INT < Build.VERSION_CODES.TIRAMISU
            || activity?.shouldShowRequestPermissionRationale(Manifest.permission.POST_NOTIFICATIONS) == false
        if (isGranted)
            clippie.continueInBackground() // Shows the notification that was held back.
        else if (willNotAskAgain)
            openNotificationSettings(context)
    }
    if (!isAllowed)
        ActionRow(stringResource(R.string.notification_title), stringResource(R.string.notification_explained), stringResource(R.string.allow)) {
            if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.TIRAMISU)
                ask.launch(Manifest.permission.POST_NOTIFICATIONS)
            else
                openNotificationSettings(context)
        }
}

private fun openNotificationSettings(context: Context) = context.startActivity(
    Intent(Settings.ACTION_APP_NOTIFICATION_SETTINGS).putExtra(Settings.EXTRA_APP_PACKAGE, context.packageName),
)
