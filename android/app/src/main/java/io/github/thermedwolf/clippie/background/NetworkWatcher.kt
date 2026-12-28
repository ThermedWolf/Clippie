package io.github.thermedwolf.clippie.background

import android.content.Context
import android.net.ConnectivityManager
import android.net.LinkProperties
import android.net.Network

/** Tells when the phone joined a network, which is the moment to look for the other devices again. */
class NetworkWatcher(context: Context, private val onJoined: () -> Unit) {
    private val connectivity = context.getSystemService(ConnectivityManager::class.java)
    private var callback: ConnectivityManager.NetworkCallback? = null

    fun setWatching(watching: Boolean) {
        val current = callback
        if (watching && current == null) {
            callback = Callback().also(connectivity::registerDefaultNetworkCallback)
        } else if (!watching && current != null) {
            connectivity.unregisterNetworkCallback(current)
            callback = null
        }
    }

    // Its address is only known here, and not yet when the network becomes available.
    private inner class Callback : ConnectivityManager.NetworkCallback() {
        override fun onLinkPropertiesChanged(network: Network, linkProperties: LinkProperties) = onJoined()
    }
}
