package io.github.thermedwolf.clippie

import android.os.Build
import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.compose.material3.MaterialTheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.SideEffect
import androidx.compose.ui.graphics.Color
import androidx.core.view.WindowCompat
import io.github.thermedwolf.clippie.ui.ClippieTheme
import io.github.thermedwolf.clippie.ui.MainScreen
import io.github.thermedwolf.clippie.ui.textOn

class MainActivity : ComponentActivity() {
    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        // Nothing may cover the question whether to add a device, and make the user tap "Accept".
        if (Build.VERSION.SDK_INT >= Build.VERSION_CODES.S)
            window.setHideOverlayWindows(true)
        setContent {
            ClippieTheme {
                MatchSystemBars()
                MainScreen(clippie)
            }
        }
    }

    /** Android's own icons at the top and bottom, on a background that the user may have chosen. */
    @Composable
    private fun MatchSystemBars() {
        val isLight = textOn(MaterialTheme.colorScheme.background) == Color.Black
        SideEffect {
            WindowCompat.getInsetsController(window, window.decorView).run {
                isAppearanceLightStatusBars = isLight
                isAppearanceLightNavigationBars = isLight
            }
        }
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
