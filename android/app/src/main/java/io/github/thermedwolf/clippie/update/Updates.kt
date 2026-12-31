package io.github.thermedwolf.clippie.update

import android.app.DownloadManager
import android.content.Context
import android.os.Environment
import android.os.SystemClock
import android.util.Log
import androidx.core.net.toUri
import io.github.thermedwolf.clippie.BuildConfig
import io.github.thermedwolf.clippie.Preferences
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import kotlinx.coroutines.flow.asStateFlow
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import java.io.IOException
import java.net.HttpURLConnection
import java.net.URL

private const val LATEST_RELEASE = "https://api.github.com/repos/ThermedWolf/Clippie/releases/latest"
private const val APK_TYPE = "application/vnd.android.package-archive"
private const val TIMEOUT_MS = 15_000
private const val HOUR_MS = 60 * 60 * 1000L
private const val DAY_MS = 24 * HOUR_MS

/** Looks for a newer Clippie when the app opens, and downloads it when the user agrees. Used on the main thread. */
class Updates(private val context: Context, private val preferences: Preferences, private val scope: CoroutineScope) {
    private val current = MutableStateFlow<Release?>(null)
    /** The version to ask the user about. */
    val offer: StateFlow<Release?> = current.asStateFlow()
    private var lastLook: Long? = null

    /** Opening the app often neither asks GitHub nor the user every time. */
    fun look() {
        if (!BuildConfig.UPDATES_ITSELF)
            return
        val now = SystemClock.elapsedRealtime()
        val hasLooked = lastLook?.let { now - it < HOUR_MS } ?: false
        val hasAnswered = System.currentTimeMillis() - preferences.updateAnswered in 0 until DAY_MS
        if (hasLooked || hasAnswered)
            return
        lastLook = now
        scope.launch {
            val answer = withContext(Dispatchers.IO) { askGitHub() }
            if (answer == null)
                lastLook = null // Without a network, the next time the app opens counts.
            else
                current.value = Release.fromGitHub(answer)?.takeIf { it.isNewerThan(installedVersion()) }
        }
    }

    fun notNow() {
        preferences.updateAnswered = System.currentTimeMillis()
        current.value = null
    }

    /** Into the Downloads folder. Android shows the progress, and opens the file when the user taps that. */
    fun download(release: Release): Boolean {
        notNow()
        val fileName = "clippie-${release.version}.apk"
        return try {
            val request = DownloadManager.Request(release.apkUrl.toUri())
                .setTitle(fileName)
                .setMimeType(APK_TYPE)
                .setNotificationVisibility(DownloadManager.Request.VISIBILITY_VISIBLE_NOTIFY_COMPLETED)
                .setDestinationInExternalPublicDir(Environment.DIRECTORY_DOWNLOADS, fileName)
            context.getSystemService(DownloadManager::class.java).enqueue(request)
            true
        } catch (problem: IllegalStateException) { // There is no Downloads folder.
            logFailure(problem)
        } catch (problem: IllegalArgumentException) { // The user turned Android's download app off.
            logFailure(problem)
        }
    }

    private fun logFailure(problem: Exception): Boolean {
        Log.w("Clippie", "The update could not be downloaded", problem)
        return false
    }

    fun installedVersion() = context.packageManager.getPackageInfo(context.packageName, 0).versionName.orEmpty()

    private fun askGitHub(): String? {
        val connection = URL(LATEST_RELEASE).openConnection() as HttpURLConnection
        return try {
            connection.connectTimeout = TIMEOUT_MS
            connection.readTimeout = TIMEOUT_MS
            connection.setRequestProperty("User-Agent", "Clippie")
            connection.inputStream.bufferedReader().use { it.readText() }
        } catch (_: IOException) {
            null
        } finally {
            connection.disconnect()
        }
    }
}
