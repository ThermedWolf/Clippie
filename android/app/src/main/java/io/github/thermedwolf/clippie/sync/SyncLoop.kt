package io.github.thermedwolf.clippie.sync

import java.util.concurrent.CancellationException
import java.util.concurrent.ExecutionException
import java.util.concurrent.RejectedExecutionException
import java.util.concurrent.ScheduledThreadPoolExecutor
import java.util.concurrent.TimeUnit

/** The one thread on which all decisions about devices are made. It sleeps until something happens. */
class SyncLoop {
    fun interface Timer {
        fun cancel()
    }

    private val executor = ScheduledThreadPoolExecutor(1) { work -> Thread(work, "clippie-sync").apply { isDaemon = true } }
        .apply { removeOnCancelPolicy = true }

    fun run(work: () -> Unit) {
        try {
            executor.execute(work)
        } catch (_: RejectedExecutionException) {
            // Clippie is closing, and there is nothing left to do it for.
        }
    }

    /** Waits until it is done, so whoever sends too much has to wait too. False when the loop has ended. */
    fun runAndWait(work: () -> Unit): Boolean = try {
        executor.submit(work).get()
        true
    } catch (_: RejectedExecutionException) {
        false
    } catch (_: CancellationException) {
        false
    } catch (_: InterruptedException) {
        false
    } catch (error: ExecutionException) {
        throw error.cause ?: error
    }

    fun after(milliseconds: Long, work: () -> Unit): Timer = try {
        val planned = executor.schedule(work, milliseconds, TimeUnit.MILLISECONDS)
        Timer { planned.cancel(false) }
    } catch (_: RejectedExecutionException) {
        Timer {}
    }

    fun close() {
        executor.shutdownNow()
    }
}
