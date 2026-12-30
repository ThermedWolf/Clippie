package io.github.thermedwolf.clippie.copies

import android.content.ClipData
import android.content.ClipDescription
import android.content.ContentProvider
import android.content.ContentValues
import android.content.Context
import android.database.Cursor
import android.database.MatrixCursor
import android.net.Uri
import android.os.ParcelFileDescriptor
import android.provider.OpenableColumns
import android.webkit.MimeTypeMap
import io.github.thermedwolf.clippie.ClippieApp
import io.github.thermedwolf.clippie.history.Clip
import io.github.thermedwolf.clippie.history.ClipContent
import java.io.File
import java.io.FileNotFoundException

/**
 * Gives an image or a received file to another app: the one the user pastes it in or shares
 * it with. Android only lets in the app that got the address from Clippie or the clipboard.
 */
class CopyProvider : ContentProvider() {
    override fun onCreate() = true

    override fun openFile(uri: Uri, mode: String): ParcelFileDescriptor {
        if (mode != "r")
            throw FileNotFoundException("copies can only be read")
        val clip = clipOf(uri)
        val file = when (clip.content) {
            is ClipContent.Image -> return openImage(clip)
            is ClipContent.Files -> clip.content.files.getOrNull(indexOf(uri))
            is ClipContent.Text -> null
        }
        return ParcelFileDescriptor.open(file ?: throw gone(), ParcelFileDescriptor.MODE_READ_ONLY)
    }

    /** Images are saved encrypted. The readable one loses its name at once, so it cannot stay behind. */
    private fun openImage(clip: Clip): ParcelFileDescriptor {
        val png = history().pictureNow(clip.id) ?: throw gone()
        val file = File.createTempFile("image", null, openedFolder(context!!).apply { mkdirs() })
        try {
            file.writeBytes(png)
            return ParcelFileDescriptor.open(file, ParcelFileDescriptor.MODE_READ_ONLY)
        } finally {
            file.delete()
        }
    }

    private fun history() = (context!!.applicationContext as ClippieApp).awaitClippie().history

    private fun clipOf(uri: Uri): Clip = idIn(uri)?.let(history()::clipNow) ?: throw gone()

    private fun indexOf(uri: Uri) = uri.pathSegments.getOrNull(1)?.toIntOrNull() ?: -1

    private fun gone() = FileNotFoundException("this copy is gone")

    /** From the address alone: Android lets every app ask this, also about a copy it may not read. */
    override fun getType(uri: Uri): String = typeOf(uri.lastPathSegment.orEmpty())

    override fun query(uri: Uri, columns: Array<out String>?, selection: String?, values: Array<out String>?, order: String?): Cursor {
        val clip = try {
            clipOf(uri)
        } catch (_: FileNotFoundException) {
            return MatrixCursor(columns ?: COLUMNS)
        }
        val size = when (clip.content) {
            is ClipContent.Image -> clip.content.size
            is ClipContent.Files -> clip.content.files.getOrNull(indexOf(uri))?.length()
            is ClipContent.Text -> null
        }
        return MatrixCursor(columns ?: COLUMNS).apply {
            addRow(
                columnNames.map {
                    when (it) {
                        OpenableColumns.DISPLAY_NAME -> uri.lastPathSegment
                        OpenableColumns.SIZE -> size
                        else -> null
                    }
                },
            )
        }
    }

    override fun insert(uri: Uri, values: ContentValues?): Uri? = null
    override fun update(uri: Uri, values: ContentValues?, selection: String?, arguments: Array<out String>?) = 0
    override fun delete(uri: Uri, selection: String?, arguments: Array<out String>?) = 0

    companion object {
        private val COLUMNS = arrayOf(OpenableColumns.DISPLAY_NAME, OpenableColumns.SIZE)
        private const val IMAGE_NAME = "image.png"

        fun authority(context: Context) = "${context.packageName}.copies"

        fun openedFolder(context: Context) = File(context.cacheDir, "opened")

        fun typeOf(name: String): String =
            MimeTypeMap.getSingleton().getMimeTypeFromExtension(name.substringAfterLast('.', "").lowercase()) ?: "application/octet-stream"

        /** The addresses of what is in a copy; none for a text. */
        fun addressesOf(context: Context, clip: Clip): List<Uri> {
            val names = when (clip.content) {
                is ClipContent.Text -> emptyList()
                is ClipContent.Image -> listOf(IMAGE_NAME)
                is ClipContent.Files -> clip.content.files.map { it.name }
            }
            return names.mapIndexed { index, name ->
                Uri.Builder().scheme("content").authority(authority(context))
                    .appendPath(clip.id.toString()).appendPath(index.toString()).appendPath(name).build()
            }
        }

        /** The number of the copy that an address names, which may be made up. */
        fun idIn(address: Uri): Long? = address.pathSegments.firstOrNull()?.toLongOrNull()

        /** For the clipboard, or to share with another app. */
        fun clipDataOf(label: String, addresses: List<Uri>): ClipData {
            val types = addresses.map { typeOf(it.lastPathSegment.orEmpty()) }.distinct()
            return ClipData(ClipDescription(label, types.toTypedArray()), ClipData.Item(addresses.first())).apply {
                addresses.drop(1).forEach { addItem(ClipData.Item(it)) }
            }
        }
    }
}
