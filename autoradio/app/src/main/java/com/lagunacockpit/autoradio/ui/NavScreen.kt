package com.lagunacockpit.autoradio.ui

import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.background
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.saveable.rememberSaveable
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.CarplayNav
import com.lagunacockpit.autoradio.ScreenLink
import kotlinx.coroutines.delay

/** Navigation de l'iPhone, reçue par l'écran secondaire CarPlay. */
@Composable
fun NavScreen() {
    var mode by rememberSaveable { mutableStateOf(0) }       // 0 : instruction, 1 : plan
    var connected by remember { mutableStateOf(CarplayNav.connected()) }
    var navigating by remember { mutableStateOf(false) }
    val status by CarplayNav.status.collectAsStateWithLifecycle()
    val t by ScreenLink.telemetry.collectAsStateWithLifecycle()
    var sh by remember { mutableStateOf<SurfaceHolder?>(null) }
    LaunchedEffect(Unit) {
        while (true) {
            connected = CarplayNav.connected()
            navigating = connected && CarplayNav.navigating()
            delay(2000)
        }
    }
    // (re)demande l'affichage quand la surface, le mode ou la connexion changent
    LaunchedEffect(sh, mode, connected) {
        val h = sh ?: return@LaunchedEffect
        if (!connected) return@LaunchedEffect
        CarplayNav.show(h.surface, if (mode == 0) CarplayNav.CARD else CarplayNav.MAP)
    }
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        Box(Modifier.weight(1f).fillMaxHeight().clip(RoundedCornerShape(22.dp)).background(Color.Black),
            contentAlignment = Alignment.Center) {
            AndroidView(factory = { ctx ->
                SurfaceView(ctx).apply {
                    holder.setFixedSize(640, 320)
                    holder.addCallback(object : SurfaceHolder.Callback {
                        override fun surfaceCreated(h: SurfaceHolder) { sh = h }
                        override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, hh: Int) {}
                        override fun surfaceDestroyed(h: SurfaceHolder) {
                            sh = null
                            CarplayNav.park(if (mode == 0) CarplayNav.CARD else CarplayNav.MAP)
                        }
                    })
                }
            }, modifier = Modifier.fillMaxWidth().aspectRatio(2f))
            if (!connected) Text("Branche l'iPhone en CarPlay", color = C.dim, fontSize = 20.sp)
        }
        Column(Modifier.width(250.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Card(Modifier.fillMaxWidth(), "Navigation CarPlay") {
                Choice(listOf("Instruction", "Plan"), mode) { mode = it }
                Text(when {
                    !connected -> "CarPlay non connecté"
                    navigating -> "Guidage en cours"
                    else -> "Lance un itinéraire sur l'iPhone (Plans, Waze, Google Maps)"
                }, color = if (navigating) C.green else C.dim, fontSize = 15.sp)
                if (status.isNotEmpty()) Text(status, color = C.amber, fontSize = 14.sp)
            }
            Card(Modifier.fillMaxWidth(), "Voiture") {
                val tt = t
                Text(if (tt?.can == true) "${tt.speed} km/h" else "-- km/h", color = C.text, fontSize = 30.sp)
            }
        }
    }
}
