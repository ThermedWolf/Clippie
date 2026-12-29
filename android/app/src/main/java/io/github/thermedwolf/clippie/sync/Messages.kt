package io.github.thermedwolf.clippie.sync

/** Field names and message types on the network; the same as in the desktop's device_sync.cpp. */
internal object Field {
    const val TYPE = "type"
    const val VALUE = "value"
    const val NAME = "name"
    const val KIND = "kind"
    const val VERSION = "version"
    const val KNOWN = "known"
    const val LATE = "late"
    const val SEQUENCE = "sequence"
}

/** The picture this device gets on the others. */
internal val OWN_KIND = DeviceKind.PHONE

internal object Type {
    const val HELLO = "hello"
    const val COMMIT = "commit"
    const val NUMBER = "number"
    const val REVEAL = "reveal"
    const val ACCEPT = "accept"
    const val DECLINE = "decline"
    const val REMOVE = "remove"
    const val SYNC = "sync"
    const val BAR = "bar"
    const val COLOR = "color"
    const val COPY = "copy"
    const val CONFIRM = "confirm"
    const val OFFER = "offer"
    const val WANT = "want"
    const val PRIVATE_COPY = "private"
}

internal fun messageOf(type: String, value: Any? = null, vararg fields: Pair<String, Any>): Message = buildMap {
    put(Field.TYPE, type)
    if (value != null)
        put(Field.VALUE, value)
    putAll(fields)
}

internal val Message.type get() = this[Field.TYPE] as? String
internal val Message.text get() = this[Field.VALUE] as? String ?: ""
internal val Message.isOn get() = this[Field.VALUE] as? Boolean ?: false
internal val Message.sequence get() = this[Field.SEQUENCE] as? Long ?: 0
