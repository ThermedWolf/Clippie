package io.github.thermedwolf.clippie.quick

import android.annotation.SuppressLint
import android.app.PendingIntent
import android.content.Intent
import android.os.Build
import android.service.quicksettings.Tile
import android.service.quicksettings.TileService

/** A button in Quick Settings that opens one of Clippie's small screens. */
abstract class ScreenTile(private val screen: Class<*>) : TileService() {
    override fun onStartListening() {
        qsTile?.apply {
            state = Tile.STATE_INACTIVE // It is a button, so it is never "on".
            updateTile()
        }
    }

    override fun onClick() {
        if (isLocked)
            unlockAndRun(::open)
        else
            open()
    }

    @SuppressLint("StartActivityAndCollapseDeprecated") // The older versions only have this one.
    private fun open() {
        val intent = Intent(this, screen).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.UPSIDE_DOWN_CAKE) {
            startActivityAndCollapse(PendingIntent.getActivity(this, 0, intent, PendingIntent.FLAG_IMMUTABLE))
        } else {
            @Suppress("DEPRECATION")
            startActivityAndCollapse(intent)
        }
    }
}

class HistoryTile : ScreenTile(HistorySheetActivity::class.java)

class SaveTile : ScreenTile(SaveClipboardActivity::class.java)
