package io.github.thermedwolf.clippie

import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import io.github.thermedwolf.clippie.ui.ClippieTheme
import io.github.thermedwolf.clippie.ui.MainScreen

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // Nothing may cover the question whether to add a device, and make the user tap "Accept".
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
            window.setHideOverlayWindows(true)
        setContent { ClippieTheme { MainScreen(clippie) } }
    }

    override fun onStart() {
        super.onStart()
        clippie.keepConnected(Clippie.Reason.APP_ON_SCREEN)
        clippie.continueInBackground()
        clippie.updates.look()
    }

    override fun onStop() {
        // Turning the phone replaces this screen at once, and must not end adding a device.
        if (!isChangingConfigurations)
            clippie.letGo(Clippie.Reason.APP_ON_SCREEN)
        super.onStop()
    }
}
