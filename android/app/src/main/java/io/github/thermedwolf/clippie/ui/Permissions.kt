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
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalWindowInfo
import androidx.compose.ui.res.stringResource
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
