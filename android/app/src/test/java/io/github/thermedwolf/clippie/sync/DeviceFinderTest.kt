package io.github.thermedwolf.clippie.sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DeviceFinderTest {
    private val id = "0123456789abcdef".repeat(4)

    @Test
    fun readsWhatItWrites() {
        val phone = FoundDevice(id, "Phone", 47653, kind = DeviceKind.PHONE)
        val call = DeviceFinder.readPacket(DeviceFinder.packetFor(phone, asks = true))!!
        assertEquals(phone, call.device)
        assertEquals(true, call.asks)
    }

    @Test
    fun acceptsKindsItDoesNotKnow() {
        for (kind in listOf("", ""","kind":"watch"""", ""","kind":7""")) {
            val packet = """{"clippie":1,"id":"$id","port":1$kind}"""
            assertEquals(packet, DeviceKind.UNKNOWN, DeviceFinder.readPacket(packet.toByteArray())!!.device.kind)
        }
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
