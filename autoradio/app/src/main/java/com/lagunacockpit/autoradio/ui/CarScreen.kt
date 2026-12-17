package com.lagunacockpit.autoradio.ui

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
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.DirectionsCar
import androidx.compose.material.icons.rounded.Lightbulb
import androidx.compose.material.icons.rounded.Speed
import androidx.compose.material.icons.rounded.Tune
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.ScreenLink
import com.lagunacockpit.autoradio.Telemetry

@Composable
fun CarScreen() {
    val tt by ScreenLink.telemetry.collectAsStateWithLifecycle()
    val d = tt
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        Box(Modifier.weight(1f).fillMaxHeight()) {
            CarView(d, Modifier.fillMaxSize())
            Column(Modifier.padding(6.dp)) {
                Big(if (d?.odometer ?: 0 > 0) fmtKm(d!!.odometer) else "--", "km", 40.sp)
                Text("Renault Laguna II · 2.0 16V", style = t(16.sp, FontWeight.Medium, C.dim))
            }
            StatusPills(d, Modifier.align(Alignment.BottomCenter).padding(bottom = 8.dp))
            Text("Glisse pour tourner, pince pour zoomer", style = t(12.sp, FontWeight.Medium, C.faint),
                modifier = Modifier.align(Alignment.TopEnd).padding(8.dp))
        }
        Column(Modifier.width(300.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Card(Modifier.fillMaxWidth(), "Conduite", Icons.Rounded.Speed, C.blue) {
                Row {
                    Column(Modifier.weight(1f)) { Big(if (d?.can == true) d.speed.toFloat() else null, 0, "km/h", 38.sp) }
                    Column(Modifier.weight(1f)) { Big(if (d?.can == true) d.rpm.toFloat() else null, 0, "tr/min", 30.sp) }
                }
                Spacer(Modifier.height(4.dp))
                Text(gearText(d) + "   ·   volant ${fmt(d?.steering ?: 0f, 0)}°", style = t(15.sp, FontWeight.Medium, C.dim))
            }
            Card(Modifier.fillMaxWidth(), "Régulateur", Icons.Rounded.Tune, C.cyan) {
                val st = d?.cruiseState ?: 0
                Text(Telemetry.CRUISE_NAMES.getOrElse(st) { "--" } + if ((d?.cruiseSpeed ?: 0) > 0) "  ${d!!.cruiseSpeed} km/h" else "",
                    style = t(20.sp, FontWeight.SemiBold, if (st == 2 || st == 5) C.cyan else C.text))
            }
            Card(Modifier.fillMaxWidth().weight(1f), "Ouvrants et feux", Icons.Rounded.DirectionsCar, C.amber) {
                Telemetry.DOOR_NAMES.forEach { (k, name) -> Indicator(name, d?.doors?.get(k) == true, "ouvert", "fermé", C.amber) }
                Spacer(Modifier.height(6.dp))
                Row {
                    Column(Modifier.weight(1f)) {
                        listOf("pos", "low", "high").forEach { k -> Indicator(Telemetry.LIGHT_NAMES[k]!!, d?.lights?.get(k) == true, "", "", C.green) }
                    }
                    Column(Modifier.weight(1f)) {
                        listOf("fogFront", "fogRear").forEach { k -> Indicator(Telemetry.LIGHT_NAMES[k]!!.replace("Antibrouillard", "Antibr."), d?.lights?.get(k) == true, "", "", C.green) }
                        Indicator("Frein à main", d?.handbrake == true, "", "", C.amber)
                    }
                }
            }
        }
    }
}

private fun gearText(d: Telemetry?): String = when {
    d == null || !d.can -> "--"
    d.reverse -> "Marche arrière"
    d.neutral -> "Point mort"
    d.gear > 0 -> "${d.gear}ᵉ rapport"
    else -> "Rapport --"
}

@Composable
private fun Indicator(name: String, on: Boolean, yes: String, no: String, color: Color) {
    Row(Modifier.fillMaxWidth().padding(vertical = 2.dp), verticalAlignment = Alignment.CenterVertically) {
        Dot(if (on) color else C.faint, 9)
        Spacer(Modifier.width(8.dp))
        Text(name, style = t(15.sp, FontWeight.Medium, if (on) C.text else C.dim), modifier = Modifier.weight(1f))
        val s = if (on) yes else no
        if (s.isNotEmpty()) Text(s, style = t(14.sp, FontWeight.SemiBold, if (on) color else C.faint))
    }
}
