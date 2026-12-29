package io.github.thermedwolf.clippie.sync

import org.junit.Assert.assertEquals
import org.junit.Assert.assertNull
import org.junit.Test

class DeviceFinderTest {
    private val id = "0123456789abcdef".repeat(4)

    @Test
    fun readsWhatItWrites() {
        val phone = FoundDevice(id, "Phone", 47653, look = DeviceLook(DeviceKind.PHONE, BarSide.RIGHT, "#3FB97F"))
        val call = DeviceFinder.readPacket(DeviceFinder.packetFor(phone, asks = true))!!
        assertEquals(phone, call.device)
        assertEquals(true, call.asks)
    }

    @Test
    fun acceptsLooksItDoesNotKnow() {
        for (look in listOf("", ""","kind":"watch","bar":"middle","color":"red"""", ""","kind":7,"bar":[],"color":{}""")) {
            val packet = """{"clippie":1,"id":"$id","port":1$look}"""
            assertEquals(packet, DeviceLook(DeviceKind.UNKNOWN, BarSide.TOP), DeviceFinder.readPacket(packet.toByteArray())!!.device.look)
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
