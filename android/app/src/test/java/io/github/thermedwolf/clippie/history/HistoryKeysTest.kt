package io.github.thermedwolf.clippie.history

import java.security.GeneralSecurityException
import java.security.ProviderException
import org.junit.Assert.assertArrayEquals
import org.junit.Assert.assertThrows
import org.junit.Test

class HistoryKeysTest {
    private val turnAround = { bytes: ByteArray -> bytes.reversedArray() }

    @Test
    fun opensWhatItMade() {
        val keys = HistoryKeys(turnAround, turnAround)
        val made = keys.make()
        assertArrayEquals(made.keys, keys.open(made.wrapped))
    }

    @Test
    fun reportsEveryFailureOfTheKeystoreTheSameWay() {
        for (failure in listOf(GeneralSecurityException(), ProviderException(), IllegalStateException())) {
            val fails = { _: ByteArray -> throw failure }
            assertThrows(HistoryKeyException::class.java) { HistoryKeys(fails, turnAround).make() }
            assertThrows(HistoryKeyException::class.java) { HistoryKeys(turnAround, fails).make() }
            assertThrows(HistoryKeyException::class.java) { HistoryKeys(turnAround, fails).open(ByteArray(1)) }
        }
    }

    @Test
    fun refusesKeysThatDoNotComeBack() {
        assertThrows(HistoryKeyException::class.java) { HistoryKeys(turnAround) { ByteArray(it.size) }.make() }
    }
}
