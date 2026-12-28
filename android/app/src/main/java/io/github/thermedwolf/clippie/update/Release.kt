package io.github.thermedwolf.clippie.update

import org.json.JSONException
import org.json.JSONObject

/** A published version of Clippie, with its Android app. */
data class Release(val version: String, val apkUrl: String) {
    fun isNewerThan(other: String): Boolean {
        val mine = numbersOf(version) ?: return false
        val theirs = numbersOf(other) ?: return false
        val firstDifference = mine.zip(theirs).firstOrNull { (a, b) -> a != b } ?: return false
        return firstDifference.first > firstDifference.second
    }

    companion object {
        private val versionPattern = Regex("""(\d{1,6})\.(\d{1,6})\.(\d{1,6})""")

        private fun numbersOf(version: String) = versionPattern.matchEntire(version)?.destructured?.toList()?.map(String::toInt)

        /** Reads what GitHub tells about a release. Nothing while its app is still being built. */
        fun fromGitHub(json: String): Release? = try {
            val answer = JSONObject(json)
            val version = answer.getString("tag_name").removePrefix("v")
            val files = answer.getJSONArray("assets")
            (0 until files.length()).map(files::getJSONObject).firstOrNull { it.getString("name").endsWith(".apk") }
                ?.let { Release(version, it.getString("browser_download_url")) }
                ?.takeIf { numbersOf(version) != null }
        } catch (_: JSONException) {
            null
        }
    }
}
