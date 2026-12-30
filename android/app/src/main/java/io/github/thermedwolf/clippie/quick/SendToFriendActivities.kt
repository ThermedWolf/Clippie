package io.github.thermedwolf.clippie.quick

import android.app.Activity
import android.content.Context
import android.content.Intent
import android.os.Bundle
import android.widget.Toast
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.lifecycle.lifecycleScope
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.clippie
import io.github.thermedwolf.clippie.copies.SendResult
import io.github.thermedwolf.clippie.sync.FriendsDevice
import io.github.thermedwolf.clippie.ui.ClippieTheme
import io.github.thermedwolf.clippie.ui.SendToFriend
import kotlinx.coroutines.launch

private fun Activity.finishWith(message: String?) {
    if (message != null)
        Toast.makeText(applicationContext, message, Toast.LENGTH_LONG).show()
    finish()
}

/** Stays open until it is sent: Android takes the permission for a shared file away once this screen closes. */
private fun ComponentActivity.sendWith(chosen: FriendsDevice?, send: suspend (FriendsDevice) -> SendResult) {
    val friends = clippie.sync.state.value.friends
    if (friends.isEmpty())
        finishWith(getString(R.string.friend_gone))
    else
        setContent { ClippieTheme { SendToFriend(friends, chosen, send, ::finishWith) } }
}

private fun Context.friendWith(id: String?) = clippie.sync.state.value.friends.find { it.id == id }

/**
 * Sends a text, image or files from another app. From "Send to a friend" it asks for whom, also
 * when there is only one, since any app can open this. Android's share menu can name the friend.
 */
class SendToFriendActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        lifecycleScope.launch { send(friendWith(clippie.friendShortcuts.deviceIn(intent.getStringExtra(Intent.EXTRA_SHORTCUT_ID)))) }
    }

    private fun send(chosen: FriendsDevice?) {
        val addresses = intent.sharedAddresses()
        if (addresses.isNotEmpty() && !isSharedText(intent.type, intent.getCharSequenceExtra(Intent.EXTRA_TEXT)))
            sendWith(chosen) { clippie.friendSender.send(addresses, it) }
        else
            sendWith(chosen) { clippie.friendSender.send(intent.sharedText(), it) }
    }
}

/** Sends what is on the clipboard to one friend. Android only lets it look once this screen has the focus. */
class SendCopiedActivity : ComponentActivity() {
    private var hasLooked = false

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (!hasFocus || hasLooked)
            return
        hasLooked = true
        val friend = friendWith(intent.getStringExtra(FRIEND)) ?: return finishWith(getString(R.string.friend_gone))
        val copy = clippie.clipboard.read()
        sendWith(friend) { clippie.friendSender.send(copy, it) }
    }

    companion object {
        private const val FRIEND = "friend"

        fun intentFor(context: Context, friendId: String): Intent =
            Intent(Intent.ACTION_SEND, null, context, SendCopiedActivity::class.java).putExtra(FRIEND, friendId)
    }
}
