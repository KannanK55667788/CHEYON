package com.visteon.connect

import android.os.Bundle
import androidx.activity.ComponentActivity
import androidx.activity.compose.setContent
import androidx.activity.enableEdgeToEdge
import androidx.core.splashscreen.SplashScreen.Companion.installSplashScreen
import com.visteon.connect.ui.RootScreen
import com.visteon.connect.ui.theme.VisteonTheme

class MainActivity : ComponentActivity() {
    private var openingVoice = false
    fun openCheyonVoice() {
        openingVoice = true
        startActivity(android.content.Intent(this, CheyonAudioActivity::class.java))
    }
    override fun onStart() {
        super.onStart()
        openingVoice = false
        (application as VisteonApp).container.navigation.startLocation()
    }
    override fun onStop() {
        if (!openingVoice) {
            (application as VisteonApp).container.stopNavigation()
            (application as VisteonApp).container.navigation.stopLocation()
        }
        openingVoice = false
        super.onStop()
    }
    override fun onCreate(savedInstanceState: Bundle?) {
        installSplashScreen()
        super.onCreate(savedInstanceState)
        enableEdgeToEdge()
        setContent {
            VisteonTheme {
                RootScreen(container = (application as VisteonApp).container)
            }
        }
    }
}
