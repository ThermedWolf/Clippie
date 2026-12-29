package io.github.thermedwolf.clippie.history

import android.database.sqlite.SQLiteException
import android.util.Log
import io.github.thermedwolf.clippie.Preferences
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
class History(private val store: HistoryStore, private val preferences: Preferences, private val scope: CoroutineScope) {
    // One at a time, in the order they were asked for.
    @OptIn(ExperimentalCoroutinesApi::class)
    private val disk = Dispatchers.IO.limitedParallelism(1)
    private var clearing: Job? = null

    private val current = MutableStateFlow(HistoryState())
    val state: StateFlow<HistoryState> = current.asStateFlow()

    init {
        // Stopping the app inside the undo window still honours the clear.
        change { finishClear() }
    }

    fun add(text: String) = change { store.add(text) }

    suspend fun text(clip: Clip): String? = withContext(disk) {
        try {
            store.text(clip.id)
        } catch (error: SQLiteException) {
            report(error)
            null
        } catch (error: HistoryKeyException) {
            report(error)
            null
        }
    }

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
        preferences.clearedUntil = 0
    }

    private fun change(work: () -> Unit) {
        scope.launch(disk) {
            try {
                work()
                val cutoff = preferences.clearedUntil
                current.value = HistoryState(store.recent(cutoff), canUndoClear = cutoff != 0L)
            } catch (error: SQLiteException) {
                report(error)
            } catch (error: HistoryKeyException) {
                report(error)
            }
        }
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
