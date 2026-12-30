package io.github.thermedwolf.clippie.background

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.os.Build
import io.github.thermedwolf.clippie.MainActivity
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.quick.HistorySheetActivity
import io.github.thermedwolf.clippie.quick.SaveClipboardActivity
import io.github.thermedwolf.clippie.sync.PairingRequest

object Notifications {
    const val BACKGROUND_ID = 1
    private const val REQUEST_ID = 2
    private const val BACKGROUND_CHANNEL = "background"
    private const val REQUEST_CHANNEL = "requests"

    fun createChannels(context: Context) = manager(context).createNotificationChannels(
        listOf(
            NotificationChannel(BACKGROUND_CHANNEL, context.getString(R.string.channel_background), NotificationManager.IMPORTANCE_LOW)
                .apply { setShowBadge(false) },
            NotificationChannel(REQUEST_CHANNEL, context.getString(R.string.channel_requests), NotificationManager.IMPORTANCE_HIGH),
        ),
    )

    fun background(context: Context): Notification = Notification.Builder(context, BACKGROUND_CHANNEL)
        .setSmallIcon(R.drawable.ic_copies)
        .setContentTitle(context.getString(R.string.background_title))
        .setContentText(context.getString(R.string.background_text))
        .setContentIntent(open(context, HistorySheetActivity::class.java))
        .addAction(saveAction(context))
        .setOngoing(true)
        .build()

    private fun saveAction(context: Context) = Notification.Action.Builder(
        null, context.getString(R.string.save_clipboard), open(context, SaveClipboardActivity::class.java),
    ).apply {
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
            setAuthenticationRequired(true)
    }.build()

    /** Another device wants to be added while Clippie is not on screen. Null takes the question away. */
    fun showRequest(context: Context, request: PairingRequest?) {
        if (request == null) {
            manager(context).cancel(REQUEST_ID)
            return
        }
        val notification = Notification.Builder(context, REQUEST_CHANNEL)
            .setSmallIcon(R.drawable.ic_copies)
            .setContentTitle(context.getString(if (request.isFriend) R.string.friend_request_title else R.string.request_title, request.name))
            .setContentText(context.getString(R.string.request_open))
            .setContentIntent(open(context, MainActivity::class.java))
            .setAutoCancel(true)
            .build()
        manager(context).notify(REQUEST_ID, notification)
    }

    private fun open(context: Context, activity: Class<*>) = PendingIntent.getActivity(
        context, 0, Intent(context, activity).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK), PendingIntent.FLAG_IMMUTABLE,
    )

    private fun manager(context: Context) = context.getSystemService(NotificationManager::class.java)
}
