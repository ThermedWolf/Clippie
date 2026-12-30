package io.github.thermedwolf.clippie.quick

import android.content.ComponentName
import android.content.Context
import android.content.pm.PackageManager
import android.content.pm.ShortcutInfo
import android.content.pm.ShortcutManager
import android.graphics.drawable.Icon
import android.os.PersistableBundle
import androidx.core.graphics.applyCanvas
import androidx.core.graphics.createBitmap
import io.github.thermedwolf.clippie.Preferences
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.sync.DeviceLook
import io.github.thermedwolf.clippie.sync.FriendsDevice
import io.github.thermedwolf.clippie.ui.DeviceDrawing
import java.util.UUID
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.withContext

/**
 * Puts the devices of friends in Android's share menu, each with its own picture, and in the menu
 * of Clippie's icon. There a tap sends what the user copied last. Android can take a while to
 * answer about them, so that is never on the main thread.
 */
class FriendShortcuts(private val context: Context, private val preferences: Preferences) {
    private val shortcuts: ShortcutManager? = context.getSystemService(ShortcutManager::class.java)

    suspend fun offer(friends: List<FriendsDevice>): Unit = withContext(Dispatchers.IO) {
        // Without friends, "Send to a friend" would only be in the way in the menus of other apps.
        val state = if (friends.isEmpty()) PackageManager.COMPONENT_ENABLED_STATE_DISABLED else PackageManager.COMPONENT_ENABLED_STATE_ENABLED
        context.packageManager.setComponentEnabledSetting(
            ComponentName(context, SendToFriendActivity::class.java), state, PackageManager.DONT_KILL_APP,
        )
        val manager = shortcuts ?: return@withContext
        val known = manager.dynamicShortcuts.associate { deviceOf(it) to it.id }
        val gone = known.filterKeys { id -> friends.none { it.id == id } }.values.toList()
        if (gone.isNotEmpty()) // Also those the user put on the home screen.
            manager.disableShortcuts(gone, context.getString(R.string.friend_gone))
        // Android refuses more than this many.
        manager.dynamicShortcuts = friends.take(manager.maxShortcutCountPerActivity).mapIndexed { rank, friend ->
            shortcutFor(friend, known[friend.id] ?: UUID.randomUUID().toString(), rank)
        }
    }

    /**
     * The device of a shortcut that the user picked. Its [id] is random, or another app could
     * name a friend, whose id is known on the network, and send something without the user.
     */
    suspend fun deviceIn(id: String?): String? = withContext(Dispatchers.IO) {
        shortcuts?.dynamicShortcuts?.find { it.id == id }?.let(::deviceOf)
    }

    /** So Android puts the friend the user sends the most to in front. */
    suspend fun used(friendId: String): Unit = withContext(Dispatchers.IO) {
        shortcuts?.dynamicShortcuts?.find { deviceOf(it) == friendId }?.let { shortcuts.reportShortcutUsed(it.id) }
    }

    private fun deviceOf(shortcut: ShortcutInfo) = shortcut.extras?.getString(DEVICE)

    private fun shortcutFor(friend: FriendsDevice, id: String, rank: Int) = ShortcutInfo.Builder(context, id)
        .setShortLabel(friend.name.ifBlank { context.getString(R.string.kind_unknown) })
        .setIcon(Icon.createWithAdaptiveBitmap(pictureOf(friend.look)))
        .setCategories(setOf(CATEGORY))
        .setIntent(SendCopiedActivity.intentFor(context, friend.id))
        .setExtras(PersistableBundle().apply { putString(DEVICE, friend.id) })
        .setLongLived(true)
        .setRank(rank)
        .build()

    /** In the middle, since Android cuts the edges off in the shape of its icons. */
    private fun pictureOf(look: DeviceLook) = HandleColors.of(context, preferences.choices.value).let { colors ->
        createBitmap(ICON_PIXELS, ICON_PIXELS).applyCanvas {
            drawColor(colors.card)
            translate((ICON_PIXELS - DeviceDrawing.WIDTH * SCALE) / 2, (ICON_PIXELS - DeviceDrawing.HEIGHT * SCALE) / 2)
            scale(SCALE, SCALE)
            DeviceDrawing(colors.line, colors.screen, ownAccent = colors.accent).draw(this, look)
        }
    }

    private companion object {
        const val DEVICE = "device"
        /** The same as in xml/shortcuts.xml. */
        const val CATEGORY = "io.github.thermedwolf.clippie.FRIEND"
        /** 108 dp on the sharpest screens. */
        const val ICON_PIXELS = 432
        const val SCALE = 5f
    }
}
