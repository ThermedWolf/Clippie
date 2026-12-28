package io.github.thermedwolf.clippie.background

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import io.github.thermedwolf.clippie.clippie

/** Continues in the background after the phone starts and after an update. */
class StartReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == Intent.ACTION_BOOT_COMPLETED || intent.action == Intent.ACTION_MY_PACKAGE_REPLACED)
            context.clippie.continueInBackground()
    }
}
