package io.github.thermedwolf.clippie.copies

import android.content.res.Resources
import android.net.Uri
import io.github.thermedwolf.clippie.R
import io.github.thermedwolf.clippie.clipboard.FoundCopy
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.ClipContent
import io.github.thermedwolf.clippie.history.History
import io.github.thermedwolf.clippie.sync.DeviceSync
import io.github.thermedwolf.clippie.sync.FriendsDevice
import java.io.File
import kotlinx.coroutines.CancellationException
import kotlinx.coroutines.async
import kotlinx.coroutines.coroutineScope
import kotlinx.coroutines.flow.first
import kotlinx.coroutines.withTimeoutOrNull

/** What became of a copy for the device of a friend. */
enum class SendResult(private val message: Int) {
    SENDING(R.string.friend_sending),
    WAITS(R.string.friend_waits),
    AWAY(R.string.friend_away),
    NOTHING(R.string.friend_nothing),
    TOO_LONG(R.string.too_long),
    NOT_USABLE(R.string.friend_not_usable);

    fun text(resources: Resources, friend: String): String = resources.getString(message, friend)
}

/** Sends a copy to the device of a friend, because the user picked both. It does not go into the history. */
class FriendSender(
    private val sync: DeviceSync, private val history: History, private val otherApps: OtherApps,
    private val readImage: suspend (Uri) -> ClipImage?,
    /** The copy in the history that Clippie's own addresses belong to. */
    private val ownCopy: suspend (List<Uri>) -> Clip?,
    /** Opens the connections, if they are not open yet. */
    private val connectTo: (FriendsDevice) -> Unit,
) {
    suspend fun send(clip: Clip, friend: FriendsDevice): SendResult = when (val content = clip.content) {
        is ClipContent.Text -> send(history.text(clip).orEmpty(), friend)
        is ClipContent.Image -> history.picture(clip)?.let { sendImage(it, friend) } ?: SendResult.NOT_USABLE
        is ClipContent.Files ->
            if (content.files.all(File::isFile)) sendFiles(OutgoingFiles(folder = null, content.files), reaches(friend), friend)
            else SendResult.NOT_USABLE
    }

    /** What is on the clipboard, also when an app marked it as private. */
    suspend fun send(copy: FoundCopy?, friend: FriendsDevice): SendResult = when {
        copy == null -> SendResult.NOTHING
        copy.addresses.isEmpty() -> if (copy.isPrivate) sendPrivate(copy.text, friend) else send(copy.text, friend)
        copy.isPrivate -> SendResult.NOT_USABLE
        // Never the newest in the history instead: a late copy goes there without the user picking it.
        copy.isOurs -> ownCopy(copy.addresses)?.let { send(it, friend) } ?: SendResult.NOTHING
        else -> send(copy.addresses, friend)
    }

    suspend fun send(text: String, friend: FriendsDevice): SendResult = problemOf(text) ?: run {
        val isThere = reaches(friend) // First, or it would arrive as a copy from earlier.
        sync.sendTo(friend.id, text)
        if (isThere) SendResult.SENDING else SendResult.WAITS
    }

    private suspend fun sendPrivate(text: String, friend: FriendsDevice): SendResult = problemOf(text) ?: run {
        if (!reaches(friend))
            return SendResult.AWAY
        sync.sendPrivateTo(friend.id, text)
        SendResult.SENDING
    }

    private fun problemOf(text: String) = when {
        text.isBlank() -> SendResult.NOTHING
        !DeviceSync.isUsable(text) -> SendResult.TOO_LONG
        else -> null
    }

    /** A single image is ready to paste there. Anything else, or one that is too large for that, goes as files. */
    suspend fun send(addresses: List<Uri>, friend: FriendsDevice): SendResult = coroutineScope {
        if (addresses.isEmpty() || !addresses.all(otherApps::isForeign))
            return@coroutineScope SendResult.NOTHING
        val isThere = async { reaches(friend) } // Meanwhile, since reading can take long as well.
        val image = addresses.singleOrNull()?.takeIf { otherApps.isImage(it) }?.let { readImage(it) }
        if (image != null)
            return@coroutineScope sendImage(image.png, friend)
        val files = otherApps.files(addresses) ?: return@coroutineScope SendResult.NOT_USABLE
        val canGo = try {
            isThere.await()
        } catch (cancelled: CancellationException) {
            files.discard()
            throw cancelled
        }
        sendFiles(files, canGo, friend)
    }

    private suspend fun sendImage(png: ByteArray, friend: FriendsDevice): SendResult {
        val isThere = reaches(friend)
        sync.sendImageTo(friend.id, png)
        return if (isThere) SendResult.SENDING else SendResult.WAITS
    }

    private fun sendFiles(files: OutgoingFiles, isThere: Boolean, friend: FriendsDevice): SendResult {
        if (!isThere) {
            files.discard()
            return SendResult.AWAY
        }
        sync.sendFilesTo(friend.id, files)
        return SendResult.SENDING
    }

    /** Clippie may have just started, or the phone may have slept, so its device gets a moment to answer. */
    private suspend fun reaches(friend: FriendsDevice): Boolean {
        connectTo(friend)
        sync.lookAround()
        return withTimeoutOrNull(REACH_MS) {
            sync.state.first { state -> state.friends.any { it.id == friend.id && it.isConnected } }
        } != null
    }

    private companion object {
        const val REACH_MS = 6_000L
    }
}
