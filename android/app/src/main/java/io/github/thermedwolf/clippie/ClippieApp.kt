package io.github.thermedwolf.clippie

import android.app.Application
import android.content.Context
import java.util.concurrent.CountDownLatch

class ClippieApp : Application() {
    lateinit var clippie: Clippie
        private set

    private val isReady = CountDownLatch(1)

    override fun onCreate() {
        super.onCreate()
        clippie = Clippie(this)
        isReady.countDown()
    }

    /** For other threads: an app that pastes can come before Clippie has started. */
    fun awaitClippie(): Clippie {
        isReady.await()
        return clippie
    }
}

val Context.clippie get() = (applicationContext as ClippieApp).clippie
