package io.github.thermedwolf.clippie.sync

/** Field names and message types on the network; the same as in the desktop's message_names.h. */
internal object Field {
    const val TYPE = "type"
    const val VALUE = "value"
    const val NAME = "name"
    const val KIND = "kind"
    const val VERSION = "version"
    const val KNOWN = "known"
    /** In `hello`, from a Clippie that knows friends' devices. */
    const val FRIENDS = "friends"
    const val LATE = "late"
    const val SEQUENCE = "sequence"
    const val SIZE = "size"
    const val FILES = "files"
}

/** The picture this device gets on the others. */
internal val OWN_KIND = DeviceKind.PHONE

internal object Type {
    const val HELLO = "hello"
    const val COMMIT = "commit"
    /**
     * Asks for a friend's device, in place of [COMMIT]: a Clippie that does not know those
     * would make it one of the user's own, and then send it everything.
     */
    const val BEFRIEND = "befriend"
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
    /** Which kinds of large copies a device takes; one that does not know them says nothing. */
    const val TAKES = "takes"
    const val LARGE = "large"
    const val NEXT = "next"
    const val PART = "part"
    const val REFUSE = "refuse"
    const val STOP = "stop"
}

/** The kinds of large copies, as they are called on the network. */
internal object LargeKind {
    const val IMAGE = "image"
    const val FILES = "files"
    val ALL = setOf(IMAGE, FILES)

    /** Only what this Clippie knows. */
    fun setOf(text: String) = text.split(' ').filter { it in ALL }.toSet()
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
