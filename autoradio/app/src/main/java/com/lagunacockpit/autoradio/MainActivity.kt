package com.lagunacockpit.autoradio

import android.Manifest
import android.content.pm.PackageManager
import android.os.Bundle
import android.view.WindowManager
import androidx.activity.ComponentActivity
import androidx.activity.OnBackPressedCallback
import androidx.activity.compose.setContent
import androidx.core.view.WindowCompat
import androidx.core.view.WindowInsetsCompat
import androidx.core.view.WindowInsetsControllerCompat
import androidx.compose.runtime.mutableStateOf
import com.lagunacockpit.autoradio.ui.CockpitApp
import com.lagunacockpit.autoradio.ui.Tab

class MainActivity : ComponentActivity() {
    private val tab = mutableStateOf(Tab.HOME)

    override fun onCreate(savedInstanceState: Bundle?) {
        super.onCreate(savedInstanceState)
        window.addFlags(WindowManager.LayoutParams.FLAG_KEEP_SCREEN_ON)
        if (intent.getBooleanExtra("demo", false)) ScreenLink.demo()
        if (intent.getBooleanExtra("roule", false)) ScreenLink.demoRolling()
        CockpitService.start(this)
        if (intent.getBooleanExtra("plein", false)) CarplayNav.fullscreen.value = true
        intent.getStringExtra("tab")?.let { name -> Tab.entries.firstOrNull { it.name == name }?.let { tab.value = it } }
        if (checkSelfPermission(Manifest.permission.ACCESS_COARSE_LOCATION) != PackageManager.PERMISSION_GRANTED) {
            requestPermissions(arrayOf(Manifest.permission.ACCESS_COARSE_LOCATION, Manifest.permission.ACCESS_FINE_LOCATION), 1)
        }
        // lanceur : « retour » ramène à l'accueil au lieu de quitter
        onBackPressedDispatcher.addCallback(this, object : OnBackPressedCallback(true) {
            override fun handleOnBackPressed() {
                if (CarplayNav.fullscreen.value) CarplayNav.fullscreen.value = false else tab.value = Tab.HOME
            }
        })
        setContent { CockpitApp(tab) }
        fullScreen()
    }

    override fun onNewIntent(intent: android.content.Intent) {
        super.onNewIntent(intent)
        // bouton HOME pressé alors qu'on est déjà là : retour à l'accueil
        if (intent.hasCategory(android.content.Intent.CATEGORY_HOME)) tab.value = Tab.HOME
        if (intent.getBooleanExtra("plein", false)) CarplayNav.fullscreen.value = true
        intent.getStringExtra("tab")?.let { name -> Tab.entries.firstOrNull { it.name == name }?.let { tab.value = it } }
        CockpitService.start(this)
    }

    override fun onRequestPermissionsResult(requestCode: Int, permissions: Array<String>, grantResults: IntArray) {
        super.onRequestPermissionsResult(requestCode, permissions, grantResults)
        Thread { Weather.refresh(this) }.start()
    }

    /** Plein écran : barres système masquées ; un glissement depuis le bord les fait réapparaître un instant. */
    private fun fullScreen() {
        WindowCompat.setDecorFitsSystemWindows(window, false)
        WindowInsetsControllerCompat(window, window.decorView).apply {
            hide(WindowInsetsCompat.Type.systemBars())
            systemBarsBehavior = WindowInsetsControllerCompat.BEHAVIOR_SHOW_TRANSIENT_BARS_BY_SWIPE
        }
    }

    override fun onWindowFocusChanged(hasFocus: Boolean) {
        super.onWindowFocusChanged(hasFocus)
        if (hasFocus) {
            fullScreen()
        }
    }

    override fun onResume() {
        super.onResume()
        fullScreen()
    }
}
