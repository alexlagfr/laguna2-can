package com.lagunacockpit.autoradio.ui

import androidx.compose.animation.AnimatedContent
import androidx.compose.animation.core.tween
import androidx.compose.animation.fadeIn
import androidx.compose.animation.fadeOut
import androidx.compose.animation.togetherWith
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.interaction.MutableInteractionSource
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Map
import androidx.compose.material.icons.rounded.Navigation
import androidx.compose.material.icons.rounded.PhoneIphone
import androidx.compose.material.icons.rounded.Apps
import androidx.compose.material.icons.rounded.DirectionsCar
import androidx.compose.material.icons.rounded.Home
import androidx.compose.material.icons.rounded.LocalGasStation
import androidx.compose.material.icons.rounded.MusicNote
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material3.Icon
import androidx.compose.material3.MaterialTheme
import androidx.compose.material3.Text
import androidx.compose.material3.darkColorScheme
import androidx.compose.runtime.Composable
import androidx.compose.runtime.MutableState
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.ScreenLink

enum class Tab(val label: String, val icon: ImageVector) {
    HOME("Accueil", Icons.Rounded.Home),
    CAR("Voiture", Icons.Rounded.DirectionsCar),
    FUEL("Carburant", Icons.Rounded.LocalGasStation),
    MEDIA("Musique", Icons.Rounded.MusicNote),
    CARPLAY("CarPlay", Icons.Rounded.PhoneIphone),
    APPS("Applis", Icons.Rounded.Apps),
    SCREEN("Réglages", Icons.Rounded.Tune),
}

@Composable
fun CockpitApp(tab: MutableState<Tab>) {
    MaterialTheme(colorScheme = darkColorScheme(primary = C.blue, background = C.bg0, surface = C.card)) {
        val cpFull = tab.value == Tab.CARPLAY && com.lagunacockpit.autoradio.CarplayNav.fullscreen.value
        Row(Modifier.fillMaxSize().background(appBackground)) {
            if (!cpFull) NavRail(tab)
            AnimatedContent(tab.value, transitionSpec = { fadeIn(tween(220)) togetherWith fadeOut(tween(160)) },
                label = "onglet", modifier = Modifier.fillMaxSize().padding(if (cpFull) 0.dp else 14.dp)) { current ->
                when (current) {
                    Tab.HOME -> HomeScreen(onOpen = { tab.value = it })
                    Tab.CAR -> CarScreen()
                    Tab.FUEL -> FuelScreen()
                    Tab.MEDIA -> MediaScreen()
                    Tab.CARPLAY -> CarplayScreen()
                    Tab.APPS -> AppsScreen()
                    Tab.SCREEN -> ScreenSettings()
                }
            }
        }
    }
}

@Composable
private fun NavRail(tab: MutableState<Tab>) {
    val state by ScreenLink.state.collectAsStateWithLifecycle()
    Column(
        Modifier.width(88.dp).fillMaxHeight()
            .background(Brush.horizontalGradient(listOf(Color(0xFF0B1219), Color(0xFF070C11))))
            .padding(vertical = 14.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
        verticalArrangement = Arrangement.spacedBy(8.dp),
    ) {
        Tab.entries.forEach { t ->
            val on = t == tab.value
            Column(
                Modifier.width(72.dp)
                    .background(if (on) Brush.verticalGradient(listOf(C.blue.copy(alpha = 0.28f), C.blue.copy(alpha = 0.12f)))
                                else Brush.verticalGradient(listOf(Color.Transparent, Color.Transparent)), RoundedCornerShape(18.dp))
                    .clickable(remember { MutableInteractionSource() }, null) { tab.value = t }
                    .padding(vertical = 10.dp),
                horizontalAlignment = Alignment.CenterHorizontally,
            ) {
                Icon(t.icon, t.label, tint = if (on) C.blue else C.dim, modifier = Modifier.size(28.dp))
                Spacer(Modifier.height(3.dp))
                Text(t.label, style = t(12.sp, FontWeight.SemiBold, if (on) C.blue else C.dim))
            }
        }
        Spacer(Modifier.weight(1f))
        val (color, text) = when (state) {
            ScreenLink.State.CONNECTED -> C.green to "Écran"
            ScreenLink.State.CONNECTING, ScreenLink.State.NO_PERMISSION -> C.amber to "Écran…"
            else -> C.red to "Pas d'écran"
        }
        Dot(color, 10)
        Text(text, style = t(11.sp, FontWeight.Medium, C.dim))
    }
}

@Composable
fun NoData(text: String = "En attente de l'écran du tableau de bord…") {
    Box(Modifier.fillMaxWidth().padding(24.dp), contentAlignment = Alignment.Center) {
        Text(text, style = t(18.sp, FontWeight.Medium, C.dim))
    }
}
