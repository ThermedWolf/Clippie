package io.github.thermedwolf.clippie.sync

import java.net.InetAddress
import java.net.InterfaceAddress
import java.net.NetworkInterface
import java.net.SocketException

/** The networks this device is on right now. */
object LocalNetwork {
    fun contains(address: InetAddress) = addresses().any { isInSubnet(address, it) }

    fun broadcastAddresses(): List<InetAddress> = addresses().mapNotNull { it.broadcast }

    private fun addresses(): List<InterfaceAddress> = try {
        NetworkInterface.getNetworkInterfaces()?.toList().orEmpty().filter { it.isUp }.flatMap { it.interfaceAddresses }
    } catch (_: SocketException) {
        emptyList() // The network went away while looking.
    }

    private fun isInSubnet(address: InetAddress, network: InterfaceAddress): Boolean {
        val own = network.address?.address ?: return false
        val other = address.address
        val prefix = network.networkPrefixLength.toInt()
        return own.size == other.size && prefix in 0..own.size * 8 && (0 until prefix).all { bitOf(own, it) == bitOf(other, it) }
    }

    private fun bitOf(bytes: ByteArray, index: Int) = bytes[index / 8].toInt() shr (7 - index % 8) and 1
}
