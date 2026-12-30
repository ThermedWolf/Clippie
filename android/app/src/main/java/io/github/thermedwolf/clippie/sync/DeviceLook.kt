package io.github.thermedwolf.clippie.sync

import io.github.thermedwolf.clippie.normalizedColor

/**
 * What a device looks like, for its picture. A device says this about itself, so
 * nothing else may depend on it.
 */
data class DeviceLook(
    val kind: DeviceKind = DeviceKind.UNKNOWN,
    val barSide: BarSide = BarSide.TOP,
    /** The color of its lit bar as "#RRGGBB", or empty when it did not tell: an older Clippie. */
    val accent: String = "",
) {
    companion object {
        /** From texts another device sent, or that were saved. */
        fun of(kind: String?, barSide: String?, accent: String) =
            DeviceLook(DeviceKind.fromName(kind), BarSide.fromName(barSide), normalizedColor(accent).orEmpty())
    }
}

/** The names are used on the network and in the saved file. */
enum class DeviceKind(val savedName: String) {
    UNKNOWN(""), DESKTOP("desktop"), LAPTOP("laptop"), PHONE("phone");

    companion object {
        /** [UNKNOWN] for any other text, such as that of a newer Clippie. */
        fun fromName(name: String?) = entries.find { it.savedName == name } ?: UNKNOWN
    }
}

/** The edge of its screen that a device has Clippie's bar on. For a phone, that is its edge handle. */
enum class BarSide(val savedName: String) {
    TOP("top"), LEFT("left"), RIGHT("right"), BOTTOM("bottom");

    companion object {
        /** [TOP] for any other text, or none: an older Clippie always has its bar there. */
        fun fromName(name: String?) = entries.find { it.savedName == name } ?: TOP
    }
}

/** What sent a copy. [friendName] is null for one of the user's own devices. */
data class CopySender(val look: DeviceLook, val friendName: String? = null) {
    val isFriend get() = friendName != null
}
