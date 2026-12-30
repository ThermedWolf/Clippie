package io.github.thermedwolf.clippie.sync

/**
 * Makes another device the user's own, or adds that of a friend. It is accepted there and confirmed here:
 * each side has to see that the codes match, or a stranger could pose as the other.
 * Used on the loop only.
 */
internal class Pairing(private val loop: SyncLoop, private val ownId: String, private val owner: Owner) {
    interface Owner {
        fun pairingChanged()
        fun paired(connection: PeerConnection, name: String, isFriend: Boolean)
        fun pairingFailed(problem: SyncProblem)
    }

    private class Session(
        val connection: PeerConnection,
        val id: String,
        val name: String,
        val look: DeviceLook,
        val isAsking: Boolean,
        val isFriend: Boolean,
        /** Of the asking device's number. */
        val commitment: ByteArray = ByteArray(0),
    ) {
        val number = PairingCode.randomNumber()
        var code = ""
        var hasCommitted = false
        var agreedHere = false
        var agreedThere = false
    }

    private var session: Session? = null
    private var limit: SyncLoop.Timer? = null
    private var lastRefusal: Long? = null

    val asked: AskedDevice?
        get() = session?.takeIf { it.isAsking }?.let { AskedDevice(it.id, it.name, it.look, it.code, isConfirming = it.agreedThere, it.isFriend) }

    val request: PairingRequest?
        get() = session?.takeIf { !it.isAsking && !it.agreedHere && it.code.isNotEmpty() }?.let { PairingRequest(it.name, it.code, it.isFriend) }

    fun uses(connection: PeerConnection) = session?.connection === connection

    /** Whether we asked for a device, and someone else answers. */
    fun isWrongDevice(connection: PeerConnection) =
        session?.let { it.connection === connection && it.isAsking && it.id != connection.peerId } ?: false

    fun ask(device: FoundDevice, isFriend: Boolean, connect: () -> PeerConnection) {
        if (session != null)
            end() // What the user asks for goes before a stranger's question.
        session = Session(connect(), device.id, device.name, device.look, isAsking = true, isFriend)
        restartLimit()
        owner.pairingChanged()
    }

    /** The asked device said hello, and with it whether it knows friends' devices. */
    fun commitTo(connection: PeerConnection, knowsFriends: Boolean) {
        val current = session ?: return
        if (current.connection !== connection || !current.isAsking || current.hasCommitted)
            return
        if (current.isFriend && !knowsFriends) {
            end(SyncProblem.Kind.TOO_OLD)
            return
        }
        current.hasCommitted = true
        connection.send(messageOf(if (current.isFriend) Type.BEFRIEND else Type.COMMIT, PairingCode.commitment(current.number)))
    }

    /** [name] is what a stranger calls itself; empty when it may not ask. */
    fun handle(connection: PeerConnection, message: Message, name: String) {
        val current = session?.takeIf { it.connection === connection }
        // A commitment is a hash, which has the same size as the numbers.
        val value = (message[Field.VALUE] as? ByteArray)?.takeIf { it.size == PairingCode.NUMBER_SIZE }
        when (message.type) {
            Type.COMMIT if value != null && current == null && !connection.isOutgoing -> answer(connection, value, name, isFriend = false)
            Type.BEFRIEND if value != null && current == null && !connection.isOutgoing -> answer(connection, value, name, isFriend = true)
            Type.NUMBER if value != null && current != null && current.hasCommitted && current.code.isEmpty() ->
                reveal(current, value)
            Type.REVEAL if value != null && current != null && !current.isAsking && current.code.isEmpty() ->
                checkRevealed(current, value)
            Type.ACCEPT if current != null && current.code.isNotEmpty() && !current.agreedThere
                && (current.isAsking || current.agreedHere) -> {
                current.agreedThere = true
                restartLimit()
                owner.pairingChanged()
                finishIfAgreed(current)
            }
            Type.DECLINE if current != null && current.isAsking -> end(SyncProblem.Kind.DID_NOT_ACCEPT)
            else -> connection.abort()
        }
    }

    private fun answer(connection: PeerConnection, commitment: ByteArray, name: String, isFriend: Boolean) {
        if (session != null || isResting() || name.isEmpty()) {
            connection.send(messageOf(Type.DECLINE))
            connection.finish()
            return
        }
        val asking = Session(connection, connection.peerId, name, DeviceLook(connection.kind), isAsking = false, isFriend, commitment)
        session = asking
        restartLimit(REVEAL_LIMIT_MS)
        connection.send(messageOf(Type.NUMBER, asking.number))
    }

    // Its number must come after our commitment, or it could choose one that gives the code it wants.
    private fun reveal(current: Session, number: ByteArray) {
        current.code = PairingCode.codeFor(PairingCode.Side(ownId, current.number), PairingCode.Side(current.id, number))
        current.connection.send(messageOf(Type.REVEAL, current.number))
        owner.pairingChanged()
    }

    private fun checkRevealed(current: Session, number: ByteArray) {
        if (!PairingCode.commitment(number).contentEquals(current.commitment)) {
            current.connection.abort()
            return
        }
        current.code = PairingCode.codeFor(PairingCode.Side(current.id, number), PairingCode.Side(ownId, current.number))
        restartLimit()
        owner.pairingChanged()
    }

    // After a request that came to nothing, strangers cannot ask again at once. This
    // also keeps someone in between from trying until the codes happen to be equal.
    private fun isResting() = lastRefusal?.let { millisecondsNow() - it < REFUSAL_REST_MS } ?: false

    /** [code] is the one the user saw; by now another device may be asking. */
    fun accept(code: String) {
        val current = session
        if (current == null || request?.code != code)
            return
        current.agreedHere = true
        restartLimit()
        current.connection.send(messageOf(Type.ACCEPT))
        owner.pairingChanged()
    }

    fun decline(code: String) {
        if (request?.code != code)
            return
        session?.connection?.send(messageOf(Type.DECLINE))
        end()
    }

    fun confirm() {
        val current = session?.takeIf { it.isAsking && it.agreedThere } ?: return
        current.agreedHere = true
        current.connection.send(messageOf(Type.ACCEPT))
        finishIfAgreed(current)
    }

    fun cancelAsking() {
        if (session?.isAsking == true)
            end()
    }

    fun stop() {
        if (session != null)
            end()
    }

    private fun finishIfAgreed(current: Session) {
        if (!current.agreedHere || !current.agreedThere)
            return
        session = null
        limit?.cancel()
        owner.paired(current.connection, current.name, current.isFriend)
    }

    fun connectionClosed(connection: PeerConnection) {
        val current = session?.takeIf { it.connection === connection } ?: return
        end(
            when {
                current.agreedHere || current.agreedThere -> SyncProblem.Kind.DID_NOT_ANSWER
                !current.isAsking -> null
                current.code.isNotEmpty() -> SyncProblem.Kind.DID_NOT_ACCEPT
                else -> SyncProblem.Kind.NOT_REACHED
            },
        )
    }

    private fun restartLimit(milliseconds: Long = LIMIT_MS) {
        limit?.cancel()
        limit = loop.after(milliseconds) {
            val current = session ?: return@after
            val otherIsSilent = if (current.isAsking) !current.agreedThere else current.agreedHere
            end(SyncProblem.Kind.DID_NOT_ANSWER.takeIf { otherIsSilent })
        }
    }

    private fun end(problem: SyncProblem.Kind? = null) {
        val ended = session ?: return
        session = null // First, because closing the connection comes back here.
        limit?.cancel()
        ended.connection.finish()
        if (!ended.isAsking)
            lastRefusal = millisecondsNow()
        if (problem != null)
            owner.pairingFailed(SyncProblem(problem, ended.name))
        owner.pairingChanged()
    }

    private fun millisecondsNow() = System.nanoTime() / 1_000_000

    private companion object {
        const val LIMIT_MS = 90_000L
        /** The first steps go by themselves. Whoever is silent there keeps others from asking. */
        const val REVEAL_LIMIT_MS = 5_000L
        const val REFUSAL_REST_MS = 30_000L
    }
}
