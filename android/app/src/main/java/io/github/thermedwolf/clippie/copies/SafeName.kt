package io.github.thermedwolf.clippie.copies

/** Names of files from other devices, made safe for every system, as in the desktop's received_files.cpp. */
object SafeName {
    const val LONGEST = 120
    /** Most systems take 255 bytes. */
    private const val LONGEST_BYTES = 240
    private const val LONGEST_EXTENSION = 12
    private const val FORBIDDEN = "<>:\"/\\|?*\uFFFD"
    /** These change the direction of what follows, which can make "exe.jpg" out of "gpj.exe". */
    private const val DIRECTIONS = "\u061C\u200E\u200F\u202A\u202B\u202C\u202D\u202E\u2066\u2067\u2068\u2069"
    private val CONTROLS = setOf(CharCategory.CONTROL, CharCategory.LINE_SEPARATOR, CharCategory.PARAGRAPH_SEPARATOR)
    /** Windows takes these for a device, whatever comes after the dot. */
    private val DEVICE = Regex("(CON|PRN|AUX|NUL|CONIN\\$|CONOUT\\$|(COM|LPT)[0-9\u00B9\u00B2\u00B3])")

    fun of(name: String): String {
        val whole = String(name.toByteArray()) // Half a character becomes a question mark this way.
        val clean = whole.map { if (it in FORBIDDEN || it in DIRECTIONS || it.category in CONTROLS) '_' else it }.joinToString("")
        val safe = withoutEnd(shortened(withoutEnd(clean.trim())))
        return when {
            safe.isEmpty() -> "file"
            DEVICE.matches(safe.substringBefore('.').trim().uppercase()) -> "_$safe"
            else -> safe
        }
    }

    /** Safe and all different, also where "a.txt" and "A.txt" are the same file. */
    fun allOf(names: List<String>): List<String> {
        val taken = mutableSetOf<String>()
        return names.map { name ->
            val safe = of(name)
            val dot = extensionOf(safe)
            val options = sequenceOf(safe) + generateSequence(2) { it + 1 }.map { "${safe.take(dot)} ($it)${safe.drop(dot)}" }
            options.first { taken.add(it.lowercase()) }
        }
    }

    private fun withoutEnd(name: String) = name.trimEnd('.', ' ')

    /** Where the extension starts, or the end when there is none worth keeping. */
    private fun extensionOf(name: String): Int {
        val dot = name.lastIndexOf('.')
        return if (dot > 0 && name.length - dot <= LONGEST_EXTENSION) dot else name.length
    }

    private fun shortened(name: String): String {
        val dot = extensionOf(name)
        var base = name.take(dot)
        val extension = name.drop(dot)
        while (base.length + extension.length > LONGEST || (base + extension).toByteArray().size > LONGEST_BYTES)
            base = base.dropLast(1)
        if (base.isNotEmpty() && base.last().isHighSurrogate())
            base = base.dropLast(1)
        return base + extension
    }
}
