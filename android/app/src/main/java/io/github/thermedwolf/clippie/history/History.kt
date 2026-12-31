package io.github.thermedwolf.clippie.history

import android.database.sqlite.SQLiteException
import android.util.Log
import io.github.thermedwolf.clippie.Preferences
import io.github.thermedwolf.clippie.copies.ClipImage
import io.github.thermedwolf.clippie.copies.ReceivedFiles
import java.io.File
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.ExperimentalCoroutinesApi
import kotlinx.coroutines.Job
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

data class HistoryState(
    /** Null until it has been read. */
    val clips: List<Clip>? = null,
    val canUndoClear: Boolean = false,
    /** The history could not be read or changed. */
    val hasProblem: Boolean = false,
)

/** What the screens show of the saved copies. Clearing waits a moment, so it can be undone. */
class History(
    private val store: HistoryStore, private val receivedFiles: ReceivedFiles, private val preferences: Preferences,
    private val scope: CoroutineScope,
) {
    // One at a time, in the order they were asked for.
    @OptIn(ExperimentalCoroutinesApi::class)
    private val disk = Dispatchers.IO.limitedParallelism(1)
    private var clearing: Job? = null

    private val current = MutableStateFlow(HistoryState())
    val state: StateFlow<HistoryState> = current.asStateFlow()

    init {
        // Stopping the app inside the undo window still honours the clear.
        change {
            finishClear()
            store.removeLoosePictures()
        }
    }

    /** Looks again which files are still there. */
    fun refresh() = change {}

    fun add(text: String, fromFriend: Boolean = false) = change { store.add(text, fromFriend) }

    /** Null when images cannot be saved: the phone is full, or cannot encrypt them. */
    suspend fun addImage(image: ClipImage, fromFriend: Boolean = false): Clip? = withContext(disk) {
        guarded {
            store.addImage(image, fromFriend).also { show() }?.let(store::clip)
        }
    }

    suspend fun addFiles(files: List<File>, fromFriend: Boolean = false): Clip? = withContext(disk) {
        guarded {
            store.addFiles(files, fromFriend).also { show() }.let(store::clip)
        }
    }

    fun moveToFront(clip: Clip) = change { store.moveToFront(clip.id) }

    suspend fun clip(id: Long): Clip? = withContext(disk) { clipNow(id) }

    suspend fun text(clip: Clip): String? = withContext(disk) { guarded { store.text(clip.id) } }

    suspend fun picture(clip: Clip): ByteArray? = withContext(disk) { pictureNow(clip.id) }

    suspend fun preview(clip: Clip): ByteArray? = withContext(disk) { guarded { store.preview(clip.id) } }

    // For another app that is pasting, on a thread that waits for it.
    fun pictureNow(id: Long): ByteArray? = guarded { store.picture(id) }
    fun clipNow(id: Long): Clip? = guarded { store.clip(id) }

    fun clear() {
        val newest = current.value.clips?.firstOrNull() ?: return
        change { preferences.clearedUntil = newest.copiedAt }
        clearing?.cancel()
        clearing = scope.launch {
            delay(UNDO_MS)
            change { finishClear() }
        }
    }

    fun undoClear() {
        clearing?.cancel()
        change { preferences.clearedUntil = 0 }
    }

    private fun finishClear() {
        val until = preferences.clearedUntil
        if (until == 0L)
            return
        // Stays hidden when the delete fails, so cleared copies never reappear on their own.
        store.removeUntil(until)
        receivedFiles.removeUntil(until)
        preferences.clearedUntil = 0
    }

    private fun change(work: () -> Unit) {
        scope.launch(disk) {
            guarded {
                work()
                show()
            }
        }
    }

    private fun show() {
        val cutoff = preferences.clearedUntil
        current.value = HistoryState(store.recent(cutoff), canUndoClear = cutoff != 0L)
    }

    private fun <T> guarded(work: () -> T): T? = try {
        work()
    } catch (error: SQLiteException) {
        report(error)
        null
    } catch (error: HistoryKeyException) {
        report(error)
        null
    } catch (_: OutOfMemoryError) {
        null // An image that is too large for this phone. The history itself is fine.
    }

    // The kind of error only: its message could hold copied text.
    private fun report(error: Exception) {
        Log.w("Clippie", "The history could not be used: ${error.javaClass.simpleName}")
        current.value = current.value.copy(clips = current.value.clips.orEmpty(), hasProblem = true)
    }

    private companion object {
        const val UNDO_MS = 6000L
    }
}
