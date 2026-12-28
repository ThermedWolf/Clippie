package io.github.thermedwolf.clippie.update

import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Test

class ReleaseTest {
    private fun answer(tag: String, vararg files: String) = files.joinToString(
        prefix = """{"tag_name": "$tag", "assets": [""", postfix = "]}",
    ) { """{"name": "$it", "browser_download_url": "https://example.com/$it"}""" }

    @Test
    fun readsTheAppFromARelease() {
        val release = Release.fromGitHub(answer("v0.5.0", "ClippieSetup-0.5.0.exe", "clippie-0.5.0.apk"))
        assertEquals(Release("0.5.0", "https://example.com/clippie-0.5.0.apk"), release)
    }

    @Test
    fun ignoresWhatCannotBeInstalled() {
        assertNull(Release.fromGitHub(answer("v0.5.0", "ClippieSetup-0.5.0.exe"))) // Still being built.
        assertNull(Release.fromGitHub(answer("nightly", "clippie.apk")))
        assertNull(Release.fromGitHub(answer("v0.5.0-beta", "clippie.apk")))
        assertNull(Release.fromGitHub("""{"message": "Not Found"}"""))
        assertNull(Release.fromGitHub("<html>"))
    }

    @Test
    fun comparesVersionsAsNumbers() {
        val release = Release("0.10.0", "")
        assertTrue(release.isNewerThan("0.9.9"))
        assertFalse(release.isNewerThan("0.10.0"))
        assertFalse(release.isNewerThan("0.10.1"))
        assertFalse(release.isNewerThan("1.0.0"))
        assertFalse(release.isNewerThan(""))
    }
}
