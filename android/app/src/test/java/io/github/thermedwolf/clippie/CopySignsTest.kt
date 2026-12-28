package io.github.thermedwolf.clippie

import io.github.thermedwolf.clippie.clipboard.CopySigns
import org.junit.Assert.assertFalse
import org.junit.Assert.assertTrue
import org.junit.Test

class CopySignsTest {
    private val english = CopySigns(listOf("Copy", "Cut"))

    @Test
    fun recognisesCopyButtons() {
        for (label in listOf("Copy", "COPY", "Copy link", "Tap to copy", "Cut"))
            assertTrue(label, english.isCopyButton(label))
        assertTrue(CopySigns(listOf("Kopiëren")).isCopyButton("Link kopiëren"))
    }

    @Test
    fun recognisesLanguagesWithoutSpaces() {
        for ((command, label) in listOf("复制" to "复制链接", "コピー" to "URLをコピー", "복사" to "복사하기", "คัดลอก" to "คัดลอกลิงก์"))
            assertTrue(label, CopySigns(listOf(command)).isCopyButton(label))
    }

    @Test
    fun ignoresOtherWords() {
        for (label in listOf("", "Copyright", "Photocopy", "Shortcuts", "Paste"))
            assertFalse(label, english.isCopyButton(label))
    }

    @Test
    fun ignoresContentThatMentionsCopying() =
        assertFalse(english.isCopyButton("Can you send me a copy of the letter from yesterday?"))

    @Test
    fun ignoresAMissingCommand() = assertFalse(CopySigns(listOf("", " ")).isCopyButton("Open"))
}
