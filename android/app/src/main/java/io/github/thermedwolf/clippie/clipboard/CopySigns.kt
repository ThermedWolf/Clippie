package io.github.thermedwolf.clippie.clipboard

/** Tells from what a button says whether it copies something, such as "Copy" or "Copy link". */
class CopySigns(commands: List<String>) {
    private val commands = commands.map { it.trim() }.filter { it.isNotEmpty() }

    /** A long label is content that happens to contain the word, such as a message. */
    fun isCopyButton(label: CharSequence): Boolean =
        label.length <= MAX_LABEL && commands.any { containsWord(label.toString(), it) }

    private fun containsWord(label: String, word: String): Boolean {
        var start = label.indexOf(word, ignoreCase = true)
        while (start >= 0) {
            val before = label.getOrNull(start - 1)
            val after = label.getOrNull(start + word.length)
            if (!isLetterOfWord(before) && !isLetterOfWord(after))
                return true
            start = label.indexOf(word, start + 1, ignoreCase = true)
        }
        return false
    }

    // Languages such as Chinese and Japanese write no spaces between words.
    private fun isLetterOfWord(letter: Char?) = letter != null && letter.isLetterOrDigit() && !Character.isIdeographic(letter.code)

    private companion object {
        const val MAX_LABEL = 40
    }
}
