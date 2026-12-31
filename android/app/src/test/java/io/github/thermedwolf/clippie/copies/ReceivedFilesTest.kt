package io.github.thermedwolf.clippie.copies

import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertEquals
import org.junit.Assert.assertFalse
import org.junit.Assert.assertNotNull
import org.junit.Assert.assertNull
import org.junit.Assert.assertTrue
import org.junit.Rule
import org.junit.Test
import org.junit.rules.TemporaryFolder
import java.io.File

class ReceivedFilesTest {
    @get:Rule val temporary = TemporaryFolder()
    private val folder get() = File(temporary.root, "received")

    private fun store(keptMs: Long = 60_000, totalBytes: Long = 1000, spareBytes: Long = 0) =
        ReceivedFiles(folder, ReceivedFiles.Limits(keptMs, totalBytes, spareBytes))

    private fun ReceivedFiles.receive(name: String, size: Int = 3, fromFriend: Boolean = false): List<File> =
        begin(listOf(AnnouncedFile(name, size.toLong())), fromFriend)!!.run {
            assertTrue(write(ByteArray(size)))
            finish()!!
        }

    @Test
    fun namesAreMadeSafe() {
        val names = mapOf(
            "../../etc/passwd" to ".._.._etc_passwd", "/etc/passwd" to "_etc_passwd", "..\\up" to ".._up", "" to "file", ".." to "file",
            "." to "file", " a . " to "a", "a\nb\u0000c" to "a_b_c", "CON" to "_CON", "com1.txt" to "_com1.txt", "nul .x" to "_nul .x",
            "a:b" to "a_b", "x\u202Egpj.exe" to "x_gpj.exe", ".bashrc" to ".bashrc", "één 🎉.txt" to "één 🎉.txt", "\uD83C" to "_",
        )
        for ((name, safe) in names)
            assertEquals(safe, SafeName.of(name))
        val long = SafeName.of("🎉".repeat(300) + ".jpeg")
        assertTrue(long.length <= SafeName.LONGEST && long.toByteArray().size <= 240 && long.endsWith("🎉.jpeg"))
        assertEquals(listOf("a.txt", "A (2).txt", "a (3).txt"), SafeName.allOf(listOf("a.txt", "A.txt", "a.txt")))
    }

    @Test
    fun filesStayOnlyWhenEveryByteArrived() {
        val store = store()
        val files = listOf(AnnouncedFile("empty", 0), AnnouncedFile("a", 4), AnnouncedFile("b", 2), AnnouncedFile("last", 0))
        val whole = store.begin(files)!!
        assertTrue(whole.write(byteArrayOf(1, 2, 3)) && whole.write(byteArrayOf(4, 5, 6)))
        val arrived = whole.finish()!!
        assertEquals(listOf("empty", "a", "b", "last"), arrived.map { it.name })
        assertArrayEquals(byteArrayOf(1, 2, 3, 4), arrived[1].readBytes())
        assertArrayEquals(byteArrayOf(5, 6), arrived[2].readBytes())

        val cutOff = store.begin(files)!!
        cutOff.write(byteArrayOf(1))
        assertNull(cutOff.finish())
        cutOff.discard()
        val tooMuch = store.begin(files)!!
        assertFalse(tooMuch.write(ByteArray(7)))
        tooMuch.discard()
        assertEquals(1, folder.list()!!.size)
    }

    @Test
    fun refusesTooMuch() {
        val store = store()
        val refused = listOf(
            emptyList(), listOf(AnnouncedFile("a", -1)), listOf(AnnouncedFile("a", ReceivedFiles.MAX_BYTES + 1)),
            List(3) { AnnouncedFile("a", Long.MAX_VALUE) }, List(2) { AnnouncedFile("a", ReceivedFiles.MAX_BYTES / 2 + 1) },
            List(ReceivedFiles.MOST_FILES + 1) { AnnouncedFile("a", 0) },
        )
        for (files in refused)
            assertNull(store.begin(files))
        assertNull(store(spareBytes = Long.MAX_VALUE / 2).begin(listOf(AnnouncedFile("a", 1))))
        assertTrue(folder.list().isNullOrEmpty())
    }

    @Test
    fun receivedFilesDoNotStay() {
        val store = store(totalBytes = 10)
        val old = store.receive("old", 6).single()
        Thread.sleep(5)
        val new = store.receive("new", 6).single() // Makes room for itself.
        assertFalse(old.exists())
        assertTrue(new.exists())
        assertTrue(store.nextRemoval()!! in System.currentTimeMillis()..System.currentTimeMillis() + 60_000)
        store.removeUntil(System.currentTimeMillis())
        assertFalse(new.exists())
        assertNull(store.nextRemoval())

        val kept = store.receive("kept").single()
        assertNotNull(store.begin(listOf(AnnouncedFile("half", 5))))
        store() // As when Clippie starts again.
        assertEquals(listOf(kept.parentFile!!.name), folder.list()!!.toList())
        Thread.sleep(5)
        store(keptMs = 1)
        assertFalse(kept.exists())
    }

    @Test
    fun filesOfFriendsPushOutOnlyEachOther() {
        val store = store(totalBytes = 12) // So 3 bytes for friends.
        val own = store.receive("own", 12).single()
        val before = store.receive("before", fromFriend = true).single()
        Thread.sleep(5)
        val after = store.receive("after", fromFriend = true).single()
        assertTrue(own.exists() && !before.exists() && after.exists())
        val next = store.receive("next", 1).single()
        assertTrue(!own.exists() && after.exists() && next.exists())
        store.removeUntil(System.currentTimeMillis())
        assertTrue(!after.exists() && !next.exists())
    }

    @Test
    fun outgoingFilesAreReadInARow() {
        val place = temporary.newFolder("outgoing")
        val files = listOf("a" to byteArrayOf(1, 2, 3), "none" to ByteArray(0), "b" to byteArrayOf(4, 5)).map { (name, content) ->
            File(place, name).apply { writeBytes(content) }
        }
        val outgoing = OutgoingFiles(place, files)
        assertArrayEquals(byteArrayOf(1, 2), outgoing.read(0, 2))
        assertArrayEquals(byteArrayOf(3, 4), outgoing.read(2, 2))
        assertArrayEquals(byteArrayOf(5), outgoing.read(4, 2))
        outgoing.keep()
        outgoing.keep()
        outgoing.release()
        assertTrue(place.exists())
        outgoing.release()
        assertFalse(place.exists())
        assertNull(outgoing.read(0, 2))
    }
}
