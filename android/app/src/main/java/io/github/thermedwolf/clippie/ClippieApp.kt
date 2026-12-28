package io.github.thermedwolf.clippie

import android.app.Application
import android.content.Context

class ClippieApp : Application() {
    lateinit var clippie: Clippie
        private set

    override fun onCreate() {
        super.onCreate()
        clippie = Clippie(this)
    }
}

val Context.clippie get() = (applicationContext as ClippieApp).clippie
