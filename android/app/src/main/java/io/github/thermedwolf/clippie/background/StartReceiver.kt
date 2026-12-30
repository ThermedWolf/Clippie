package io.github.thermedwolf.clippie.background

import android.app.AlarmManager
import android.app.PendingIntent
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import io.github.thermedwolf.clippie.clippie

/**
 * Continues in the background after the phone starts and after an update. Also removes
 * received files once their time is over, which must not wait until Clippie is opened again.
 */
class StartReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        if (intent.action == Intent.ACTION_BOOT_COMPLETED || intent.action == Intent.ACTION_MY_PACKAGE_REPLACED)
            context.clippie.continueInBackground()
        else if (intent.action == ACTION_REMOVE_FILES)
            context.clippie.removeOldFiles()
    }

    companion object {
        private const val ACTION_REMOVE_FILES = "io.github.thermedwolf.clippie.REMOVE_FILES"

        /** Around [moment]. After the phone restarts, Clippie starts and plans it again. */
        fun planRemoval(context: Context, moment: Long) {
            val intent = Intent(context, StartReceiver::class.java).setAction(ACTION_REMOVE_FILES)
            val removal = PendingIntent.getBroadcast(context, 0, intent, PendingIntent.FLAG_IMMUTABLE)
            context.getSystemService(AlarmManager::class.java).set(AlarmManager.RTC, moment, removal)
        }
    }
}
