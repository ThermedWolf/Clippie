package io.github.thermedwolf.clippie.sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DeviceFinderTest {
    private val id = "0123456789abcdef".repeat(4)

    @Test
    fun readsWhatItWrites() {
        val call = DeviceFinder.readPacket(DeviceFinder.packetFor(FoundDevice(id, "Phone", 47653), asks = true))!!
        assertEquals(FoundDevice(id, "Phone", 47653), call.device)
        assertEquals(true, call.asks)
    }

    @Test
    fun refusesWrongPackets() {
        val wrong = listOf(
            "", "[]", "hello", """{"clippie":2,"id":"$id","port":1}""", """{"clippie":1,"id":"short","port":1}""",
            """{"clippie":1,"id":"$id","port":0}""", """{"clippie":1,"id":"$id","port":65536}""",
            """{"clippie":1,"id":"$id","port":1,"name":"${"x".repeat(1024)}"}""",
        )
        for (packet in wrong)
            assertNull(packet, DeviceFinder.readPacket(packet.toByteArray()))
    }

    @Test
    fun cleansNames() {
        assertEquals("Phone of Sam", DeviceFinder.cleanName("  Phone\n of\u202E \u0007 Sam "))
        assertEquals(40, DeviceFinder.cleanName("x".repeat(99)).length)
    }
}
