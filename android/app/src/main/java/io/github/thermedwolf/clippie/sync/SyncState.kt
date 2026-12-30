package io.github.thermedwolf.clippie.sync

/** What the screens show about the other devices. */
data class SyncState(
    val yours: List<YourDevice> = emptyList(),
    val nearby: List<NearbyDevice> = emptyList(),
    val isSearching: Boolean = false,
    /** This device asked another one. */
    val asked: AskedDevice? = null,
    /** Another device wants to become the user's. */
    val request: PairingRequest? = null,
    val problem: SyncProblem? = null,
    /** Images or files are on their way to another device, which can take a while. */
    val isSending: Boolean = false,
)

enum class DeviceStatus { NOT_CONNECTED, CONNECTED, TURNED_OFF_THERE }

data class YourDevice(
    val id: String,
    val name: String,
    val look: DeviceLook,
    val status: DeviceStatus,
    val sync: Boolean,
    val sharesPrivate: Boolean,
    val takesFiles: Boolean,
)

data class NearbyDevice(val id: String, val name: String, val look: DeviceLook)

/** The code is shown on both devices, and empty until it is known. */
data class AskedDevice(
    val id: String,
    val name: String,
    val look: DeviceLook,
    val code: String,
    /** It accepted; the user still has to compare the codes here. */
    val isConfirming: Boolean,
)

data class PairingRequest(val name: String, val code: String)

data class SyncProblem(val kind: Kind, val name: String = "") {
    enum class Kind { DID_NOT_ANSWER, DID_NOT_ACCEPT, NOT_REACHED, NO_NETWORK, NO_KEY, NOT_SAVED }
}
