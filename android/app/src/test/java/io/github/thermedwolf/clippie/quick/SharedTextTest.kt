package io.github.thermedwolf.clippie.quick

import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class SharedTextTest {
    @Test
    fun aTextCountsMoreThanWhatIsAddedToIt() {
        assertTrue(isSharedText("text/plain", "https://example.org"))
        assertFalse(isSharedText("text/plain", null)) // A text file.
        assertFalse(isSharedText("text/plain", " "))
        assertFalse(isSharedText("image/png", "a caption"))
    }
}
