package io.github.thermedwolf.clippie.quick

import android.content.ComponentName
import android.content.Context
import android.content.Intent
import io.github.thermedwolf.clippie.copies.CopyProvider
import io.github.thermedwolf.clippie.history.Clip

/** Opens Android's share menu for an image or files: also the way to keep them, as in Files or Drive. */
fun shareCopy(context: Context, clip: Clip) {
    val addresses = CopyProvider.addressesOf(context, clip)
    if (addresses.isEmpty())
        return
    val types = addresses.map { CopyProvider.typeOf(it.lastPathSegment.orEmpty()) }.distinct()
    val send = Intent(if (addresses.size == 1) Intent.ACTION_SEND else Intent.ACTION_SEND_MULTIPLE).apply {
        type = types.singleOrNull() ?: "*/*"
        if (addresses.size == 1)
            putExtra(Intent.EXTRA_STREAM, addresses.single())
        else
            putParcelableArrayListExtra(Intent.EXTRA_STREAM, ArrayList(addresses))
        clipData = CopyProvider.clipDataOf("Clippie", addresses) // This is what the permission goes by.
        addFlags(Intent.FLAG_GRANT_READ_URI_PERMISSION)
    }
    // It is in Clippie already, where it has a button of its own for friends.
    val own = arrayOf(SaveActivity::class, SendFilesActivity::class, SendToFriendActivity::class)
        .map { ComponentName(context, it.java) }.toTypedArray()
    context.startActivity(Intent.createChooser(send, null).putExtra(Intent.EXTRA_EXCLUDE_COMPONENTS, own))
}
