package io.github.thermedwolf.clippie.sync

/**
 * What a device looks like, for its picture. A device says this about itself, so
 * nothing else may depend on it. The names are used on the network and in the saved file.
 */
enum class DeviceKind(val savedName: String) {
    UNKNOWN(""), DESKTOP("desktop"), LAPTOP("laptop"), PHONE("phone");

    companion object {
        /** [UNKNOWN] for any other text, such as that of a newer Clippie. */
        fun fromName(name: String?) = entries.find { it.savedName == name } ?: UNKNOWN
    }
}
