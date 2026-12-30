package io.github.thermedwolf.clippie.history

import java.io.File

/** One saved copy, with only the start of its text. For files that is their names. */
data class Clip(val id: Long, val preview: String, val copiedAt: Long, val content: ClipContent = ClipContent.Text)

sealed interface ClipContent {
    data object Text : ClipContent

    data class Image(val width: Int, val height: Int, val size: Long) : ClipContent

    /** Received from another device. */
    data class Files(val files: List<File>, val size: Long) : ClipContent
}
