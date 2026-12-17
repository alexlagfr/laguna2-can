package com.lagunacockpit.autoradio.ui

import androidx.compose.foundation.layout.Arrangement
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
import androidx.compose.material.icons.rounded.LocalGasStation
import androidx.compose.material.icons.rounded.Route
import androidx.compose.material.icons.rounded.ShowChart
import androidx.compose.material.icons.rounded.RestartAlt
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.material3.TextButton
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.ScreenLink

@Composable
fun FuelScreen() {
    val tt by ScreenLink.telemetry.collectAsStateWithLifecycle()
    val history by ScreenLink.flowHistory.collectAsStateWithLifecycle()
    val d = tt
    var confirm by remember { mutableStateOf(false) }
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        Column(Modifier.weight(1f).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Card(Modifier.fillMaxWidth().weight(1.1f), "Réservoir", Icons.Rounded.LocalGasStation, C.green) {
                Row(Modifier.fillMaxSize(), verticalAlignment = Alignment.CenterVertically) {
                    val ok = d?.fuelLevelValid == true
                    val l = d?.fuelLevel ?: 0f
                    Ring(if (ok) l / (d?.tank ?: 68) else 0f, fuelColor(l), Modifier.size(170.dp), 20f) {
                        Column(horizontalAlignment = Alignment.CenterHorizontally) {
                            Big(if (ok) l else null, 0, "", 58.sp)
                            Text("sur ${d?.tank ?: 68} L", style = t(14.sp, FontWeight.Medium, C.dim))
                        }
                    }
                    Spacer(Modifier.width(20.dp))
                    Column {
                        Label("Autonomie")
                        Big(if (d != null && d.range > 0) d.range else null, 0, "km", 48.sp)
                        Text(if (d != null && d.range > 0) "d'après ta consommation moyenne" else "roule encore un peu",
                            style = t(14.sp, FontWeight.Medium, C.dim))
                    }
                }
            }
            Card(Modifier.fillMaxWidth().weight(1f), "En ce moment", Icons.Rounded.ShowChart, C.cyan) {
                Row(verticalAlignment = Alignment.Bottom) {
                    when {
                        d == null || !d.flowValid -> Big(null, 1, "", 44.sp)
                        d.moving -> Big(d.l100, 1, "L/100 km", 44.sp)
                        else -> Big(d.flowLh, 1, "L/h à l'arrêt", 44.sp)
                    }
                    Spacer(Modifier.weight(1f))
                    if (d != null && d.flowValid) Text("débit ${fmt(d.flowLh)} L/h", style = t(15.sp, FontWeight.Medium, C.dim))
                }
                Spacer(Modifier.height(6.dp))
                Sparkline(history, C.cyan, Modifier.fillMaxWidth().weight(1f))
                Text("Débit des 5 dernières minutes", style = t(12.sp, FontWeight.Medium, C.faint))
            }
        }
        Column(Modifier.width(330.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            Card(Modifier.fillMaxWidth().weight(1.15f), "Trajet en cours", Icons.Rounded.Route, C.blue) {
                Big(if (d != null && d.tripAverage > 0) d.tripAverage else null, 1, "L/100", 40.sp)
                Spacer(Modifier.height(4.dp))
                Line("Distance", "${fmt(d?.tripKm ?: 0f)} km")
                Line("Durée", duration(d?.tripSeconds ?: 0))
                Line("Carburant", "${fmt(d?.tripLitres ?: 0f, 2)} L")
                Line("Vitesse max", "${fmt(d?.tripMaxKmh ?: 0f, 0)} km/h")
            }
            Card(Modifier.fillMaxWidth().weight(1f), "Depuis le plein", Icons.Rounded.LocalGasStation, C.green) {
                Big(if (d != null && d.totalAverage > 0) d.totalAverage else null, 1, "L/100", 40.sp)
                Line("Distance", "${fmt(d?.totalKm ?: 0f, 0)} km")
                Line("Carburant", "${fmt(d?.totalLitres ?: 0f)} L")
                Spacer(Modifier.weight(1f))
                Button(onClick = { confirm = true }, colors = ButtonDefaults.buttonColors(containerColor = C.glassTop)) {
                    Icon(Icons.Rounded.RestartAlt, null, tint = C.text, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(6.dp))
                    Text("Remettre à zéro", style = t(15.sp, FontWeight.SemiBold))
                }
            }
        }
    }
    if (confirm) AlertDialog(
        onDismissRequest = { confirm = false },
        title = { Text("Remettre la consommation à zéro ?", style = t(20.sp, FontWeight.SemiBold)) },
        text = { Text("À faire après le plein. Astuce : régulateur → limiteur deux fois, à l'arrêt, fait pareil.",
            style = t(16.sp, FontWeight.Medium, C.dim)) },
        confirmButton = { TextButton(onClick = { ScreenLink.resetConsumption(); confirm = false }) { Text("Remettre à zéro") } },
        dismissButton = { TextButton(onClick = { confirm = false }) { Text("Annuler") } },
        containerColor = C.card,
    )
}

@Composable
fun Line(name: String, value: String) {
    Row(Modifier.fillMaxWidth().padding(vertical = 1.dp)) {
        Text(name, style = t(16.sp, FontWeight.Medium, C.dim), modifier = Modifier.weight(1f))
        Text(value, style = t(16.sp, FontWeight.SemiBold))
    }
}
