package io.github.thermedwolf.clippie.ui

import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.heightIn
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalResources
import androidx.compose.ui.res.stringResource
import androidx.compose.ui.semantics.Role
import androidx.compose.ui.unit.dp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import io.github.thermedwolf.clippie.Clippie
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.copies.SendResult
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.sync.FriendsDevice

/**
 * What the button for a friend on a copy does, or null while there is no friend's device. Shows
 * the questions for that itself. [onEnd] gets what to tell the user.
 */
@Composable
fun sendingToFriend(clippie: Clippie, onEnd: (String) -> Unit): ((Clip) -> Unit)? {
    val devices by clippie.sync.state.collectAsStateWithLifecycle()
    var sending by remember { mutableStateOf<Clip?>(null) }
    sending?.let { clip ->
        SendToFriend(devices.friends, devices.friends.singleOrNull(), { clippie.friendSender.send(clip, it) }) { message ->
            sending = null
            message?.let(onEnd)
        }
    }
    return if (devices.friends.isEmpty()) null else { clip -> sending = clip }
}

/** Asks for whom it is, unless that is [chosen] already, and sends it. [onEnd] gets null when the user stopped. */
@Composable
fun SendToFriend(
    friends: List<FriendsDevice>, chosen: FriendsDevice?, send: suspend (FriendsDevice) -> SendResult, onEnd: (String?) -> Unit,
) {
    val resources = LocalResources.current
    var picked by remember { mutableStateOf(chosen) }
    val friend = picked
    if (friend == null) {
        FriendPicker(friends, onPick = { picked = it }, onCancel = { onEnd(null) })
        return
    }
    LaunchedEffect(friend.id) { onEnd(send(friend).text(resources, friend.name)) }
    WaitingDialog(stringResource(R.string.friend_connecting, friend.name)) { onEnd(null) }
}

@Composable
private fun FriendPicker(friends: List<FriendsDevice>, onPick: (FriendsDevice) -> Unit, onCancel: () -> Unit) = AlertDialog(
    onDismissRequest = onCancel,
    title = { Text(stringResource(R.string.send_to)) },
    text = {
        Column(Modifier.verticalScroll(rememberScrollState())) {
            for (friend in friends)
                Row(
                    Modifier.fillMaxWidth().clickable(role = Role.Button) { onPick(friend) }.heightIn(min = 56.dp).padding(vertical = Space.small),
                    Arrangement.spacedBy(Space.large), Alignment.CenterVertically,
                ) {
                    DevicePicture(friend.look, friend.isConnected)
                    Text(friend.name, style = MaterialTheme.typography.bodyLarge)
                }
        }
    },
    confirmButton = { TextButton(onCancel) { Text(stringResource(R.string.cancel)) } },
)
