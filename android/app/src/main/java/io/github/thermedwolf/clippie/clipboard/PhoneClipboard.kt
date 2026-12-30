package io.github.thermedwolf.clippie.clipboard

import android.content.ClipData
import android.content.ClipDescription
import android.content.ClipboardManager
import android.content.ContentResolver
import android.content.Context
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.os.PersistableBundle
import android.os.PowerManager
import android.os.SystemClock
import io.github.thermedwolf.clippie.copies.CopyProvider

/** A text, or images and files, found on the clipboard. */
class FoundCopy(
    val text: String,
    /** Where the app that made the copy keeps them; empty for a text. */
    val addresses: List<Uri>,
    /** Marked by the app it came from, as password managers do. */
    val isPrivate: Boolean,
    /** Clippie put it there itself, so it is not new. */
    val isOurs: Boolean,
    /** When it was copied. */
    val timestamp: Long,
)

/**
 * The clipboard of the phone. Any app may write to it, but Android only lets the
 * app on screen and the active keyboard read it. Used on the main thread.
 */
class PhoneClipboard(context: Context, private val onPrivateGone: () -> Unit) {
    val manager: ClipboardManager = context.getSystemService(ClipboardManager::class.java)
    private val power = context.getSystemService(PowerManager::class.java)
    private val main = Handler(Looper.getMainLooper())
    private var awake: PowerManager.WakeLock? = null
    private var placedAt = -JUST_MS
    private val forgetPrivate = Runnable(::clearPrivate)

    /** Clippie must keep running until this is false, or the password stays. */
    var holdsPrivate = false
        private set

    /** Whether a change of the clipboard at this moment is most likely Clippie's own. */
    val hasJustPlaced get() = SystemClock.elapsedRealtime() - placedAt < JUST_MS

    /** Null when there is nothing Clippie knows, or when Clippie may not look right now. */
    fun read(): FoundCopy? {
        val clip = manager.primaryClip ?: return null
        val items = List(clip.itemCount, clip::getItemAt)
        // Some apps add where a text came from, which is no file.
        val text = items.firstOrNull()?.text?.toString()
        val addresses = if (text == null) items.mapNotNull { it.uri }.filter { it.scheme == ContentResolver.SCHEME_CONTENT } else emptyList()
        if (text == null && addresses.isEmpty())
            return null
        val description = clip.description
        return FoundCopy(
            text.orEmpty(), addresses,
            isPrivate = description.extras?.getBoolean(SENSITIVE) ?: false,
            isOurs = isOurs(description),
            timestamp = description.timestamp,
        )
    }

    /** False when Android refuses it, which it does for very long texts. */
    fun place(text: String): Boolean = place(ClipData.newPlainText(LABEL, text))

    /** An image or files, which [CopyProvider] gives to the app that pastes them. */
    fun place(addresses: List<Uri>): Boolean = place(CopyProvider.clipDataOf(LABEL, addresses))

    private fun place(clip: ClipData): Boolean {
        val isPlaced = set(clip)
        if (isPlaced && holdsPrivate)
            stopForgetting()
        return isPlaced
    }

    /** Leaves the clipboard again after [PRIVATE_MS]. False when Android refuses it. */
    fun placePrivate(text: String): Boolean {
        val clip = ClipData.newPlainText(LABEL, text)
        clip.description.extras = PersistableBundle().apply { putBoolean(SENSITIVE, true) }
        if (!set(clip))
            return false
        stopCounting()
        // A sleeping phone would stop counting, and keep the password until long after it wakes.
        awake = power.newWakeLock(PowerManager.PARTIAL_WAKE_LOCK, "clippie:private").apply {
            setReferenceCounted(false)
            acquire(PRIVATE_MS + 1000)
        }
        main.postDelayed(forgetPrivate, PRIVATE_MS)
        holdsPrivate = true
        return true
    }

    private fun set(clip: ClipData): Boolean = try {
        manager.setPrimaryClip(clip)
        placedAt = SystemClock.elapsedRealtime()
        true
    } catch (_: RuntimeException) {
        false // TransactionTooLargeException, wrapped.
    }

    private fun clearPrivate() {
        // Clippie can only see a newer copy while it is on screen. Otherwise it clears
        // anyway: better too much than a password left behind.
        val visible = manager.primaryClipDescription
        if (visible == null || isOurs(visible))
            manager.clearPrimaryClip()
        stopForgetting()
    }

    private fun stopForgetting() {
        stopCounting()
        holdsPrivate = false
        onPrivateGone()
    }

    private fun stopCounting() {
        main.removeCallbacks(forgetPrivate)
        awake?.release()
        awake = null
    }

    private fun isOurs(description: ClipDescription) = description.label == LABEL

    private companion object {
        const val LABEL = "Clippie"
        const val PRIVATE_MS = 30_000L
        const val JUST_MS = 1500L
        /** ClipDescription.EXTRA_IS_SENSITIVE, which older versions do not name but may carry. */
        const val SENSITIVE = "android.content.extra.IS_SENSITIVE"
    }
}
