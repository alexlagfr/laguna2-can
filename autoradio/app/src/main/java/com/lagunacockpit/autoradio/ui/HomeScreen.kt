package com.lagunacockpit.autoradio.ui

import androidx.compose.foundation.ExperimentalFoundationApi
import androidx.compose.foundation.Image
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.combinedClickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ExperimentalLayoutApi
import androidx.compose.foundation.layout.FlowRow
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.lazy.LazyRow
import androidx.compose.foundation.lazy.items
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.AcUnit
import androidx.compose.material.icons.rounded.Bolt
import androidx.compose.material.icons.rounded.BlurOn
import androidx.compose.material.icons.rounded.CarCrash
import androidx.compose.material.icons.rounded.Cloud
import androidx.compose.material.icons.rounded.LocalGasStation
import androidx.compose.material.icons.rounded.Lock
import androidx.compose.material.icons.rounded.LockOpen
import androidx.compose.material.icons.rounded.Speed
import androidx.compose.material.icons.rounded.Thermostat
import androidx.compose.material.icons.rounded.Umbrella
import androidx.compose.material.icons.rounded.WbCloudy
import androidx.compose.material.icons.rounded.WbSunny
import androidx.compose.material.icons.rounded.Warning
import androidx.compose.material.icons.rounded.Highlight
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.AppEntry
import com.lagunacockpit.autoradio.Apps
import com.lagunacockpit.autoradio.ScreenLink
import com.lagunacockpit.autoradio.Telemetry
import com.lagunacockpit.autoradio.Weather
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.withContext
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale

@Composable
fun HomeScreen(onOpen: (Tab) -> Unit) {
    val t by ScreenLink.telemetry.collectAsStateWithLifecycle()
    val history by ScreenLink.flowHistory.collectAsStateWithLifecycle()
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        Column(Modifier.weight(1f).fillMaxHeight()) {
            ClockWeather()
            Box(Modifier.weight(1f).fillMaxWidth()) {
                CarView(t, Modifier.fillMaxSize().clickable { onOpen(Tab.CAR) })
                StatusPills(t, Modifier.align(Alignment.BottomCenter).padding(bottom = 6.dp))
            }
            Favorites()
        }
        Column(Modifier.width(292.dp).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(12.dp)) {
            FuelCard(t, Modifier.weight(1f).fillMaxWidth().clickable { onOpen(Tab.FUEL) })
            ConsumptionCard(t, history, Modifier.weight(1f).fillMaxWidth().clickable { onOpen(Tab.FUEL) })
            EngineCard(t, Modifier.weight(0.8f).fillMaxWidth())
        }
    }
}

@Composable
private fun ClockWeather() {
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(Unit) { while (true) { now = System.currentTimeMillis(); delay(1000) } }
    val w by Weather.current.collectAsStateWithLifecycle()
    Row(Modifier.fillMaxWidth().padding(start = 6.dp), verticalAlignment = Alignment.CenterVertically) {
        Text(SimpleDateFormat("HH:mm", Locale.FRANCE).format(Date(now)), style = t(78.sp, FontWeight.SemiBold))
        Spacer(Modifier.width(18.dp))
        Column(Modifier.weight(1f)) {
            Text(SimpleDateFormat("EEEE d MMMM", Locale.FRANCE).format(Date(now)).replaceFirstChar { it.uppercase() },
                style = t(22.sp, FontWeight.Medium, C.dim))
            val ww = w
            if (ww != null) Row(verticalAlignment = Alignment.CenterVertically) {
                Icon(weatherIcon(ww.code), null, tint = C.amber, modifier = Modifier.size(24.dp))
                Spacer(Modifier.width(8.dp))
                Text("${fmt(ww.temperature, 0)}°  ${ww.label}", style = t(20.sp, FontWeight.Medium))
                Spacer(Modifier.width(10.dp))
                Text("${fmt(ww.min, 0)}° / ${fmt(ww.max, 0)}°", style = t(16.sp, FontWeight.Medium, C.dim))
            }
        }
    }
}

fun weatherIcon(code: Int): ImageVector = when (code) {
    0, 1 -> Icons.Rounded.WbSunny
    2 -> Icons.Rounded.WbCloudy
    3 -> Icons.Rounded.Cloud
    45, 48 -> Icons.Rounded.BlurOn
    71, 73, 75, 77, 85, 86 -> Icons.Rounded.AcUnit
    95, 96, 99 -> Icons.Rounded.Bolt
    else -> Icons.Rounded.Umbrella
}

@OptIn(ExperimentalLayoutApi::class)
@Composable
fun StatusPills(t: Telemetry?, modifier: Modifier = Modifier) {
    FlowRow(modifier, horizontalArrangement = Arrangement.spacedBy(8.dp, Alignment.CenterHorizontally),
        verticalArrangement = Arrangement.spacedBy(6.dp)) {
        when {
            t == null -> Pill("Écran non relié", C.dim)
            !t.can -> Pill("Contact coupé", C.dim)
            else -> {
                val open = Telemetry.DOOR_NAMES.filter { t.doors[it.key] == true }.values
                if (open.isNotEmpty()) Pill(open.joinToString(", ") + " ouvert", C.amber, Icons.Rounded.CarCrash)
                when (t.locked) {
                    1 -> Pill("Verrouillée", C.blue, Icons.Rounded.Lock)
                    0 -> Pill("Déverrouillée", C.dim, Icons.Rounded.LockOpen)
                }
                if (t.handbrake) Pill("Frein à main", C.amber, Icons.Rounded.Warning)
                if (t.lights["low"] == true || t.lights["high"] == true) Pill("Phares", C.green, Icons.Rounded.Highlight)
                if (t.belt == 0 && t.speed > 5) Pill("Ceinture", C.red, Icons.Rounded.Warning)
            }
        }
    }
}

@Composable
fun FuelCard(t: Telemetry?, modifier: Modifier) {
    Card(modifier, "Carburant", Icons.Rounded.LocalGasStation, C.green) {
        Row(Modifier.fillMaxSize(), verticalAlignment = Alignment.CenterVertically) {
            val ok = t?.fuelLevelValid == true
            val litres = t?.fuelLevel ?: 0f
            Ring(if (ok) litres / (t?.tank ?: 68) else 0f, fuelColor(litres), Modifier.size(104.dp), 16f) {
                Column(horizontalAlignment = Alignment.CenterHorizontally) {
                    Big(if (ok) litres else null, 0, "", 34.sp)
                    Text("litres", style = t(12.sp, FontWeight.Medium, C.dim))
                }
            }
            Spacer(Modifier.width(14.dp))
            Column {
                Label("Autonomie")
                Big(if (t != null && t.range > 0) t.range else null, 0, "km", 32.sp)
                if (ok) Text("${fmt(litres * 100 / (t?.tank ?: 68), 0)} % du réservoir", style = t(13.sp, FontWeight.Medium, C.dim))
            }
        }
    }
}

@Composable
fun ConsumptionCard(t: Telemetry?, history: List<Float>, modifier: Modifier) {
    Card(modifier, "Consommation", Icons.Rounded.Speed, C.cyan) {
        Box(Modifier.fillMaxSize()) {
            Sparkline(history, C.cyan, Modifier.fillMaxWidth().height(46.dp).align(Alignment.BottomCenter))
            Column {
                when {
                    t == null || !t.flowValid -> Big(null, 1, "", 40.sp)
                    t.moving -> Big(t.l100, 1, "L/100", 40.sp)
                    else -> Big(t.flowLh, 1, "L/h", 40.sp)
                }
                if (t != null) Text(
                    (if (t.tripAverage > 0) "trajet ${fmt(t.tripAverage)}" else "trajet --") +
                        (if (t.totalAverage > 0) "  ·  plein ${fmt(t.totalAverage)}" else ""),
                    style = t(14.sp, FontWeight.Medium, C.dim))
            }
        }
    }
}

@Composable
fun EngineCard(t: Telemetry?, modifier: Modifier) {
    val ok = t?.can == true && t.coolantValid
    val coolant = t?.coolant ?: 0
    val color = when { !ok -> C.faint; coolant < 60 -> C.blue; coolant > 105 -> C.red; else -> C.green }
    Card(modifier, "Moteur", Icons.Rounded.Thermostat, color) {
        Row(verticalAlignment = Alignment.Bottom) {
            Big(if (ok) coolant.toFloat() else null, 0, "°C", 36.sp, color)
            Spacer(Modifier.weight(1f))
            Column(horizontalAlignment = Alignment.End) {
                Text(if (t?.can == true) "${t.rpm} tr/min" else "--", style = t(17.sp, FontWeight.SemiBold))
                Text(if (ok && coolant < 60) "moteur froid" else if (t?.can == true) "${t.speed} km/h" else "",
                    style = t(13.sp, FontWeight.Medium, C.dim))
            }
        }
    }
}

@Composable
private fun Favorites() {
    val context = LocalContext.current
    var apps by remember { mutableStateOf<List<AppEntry>>(emptyList()) }
    LaunchedEffect(Unit) {
        val all = withContext(Dispatchers.IO) { Apps.list(context) }
        apps = Apps.favorites(context).mapNotNull { p -> all.firstOrNull { it.pkg == p } }
    }
    val shape = RoundedCornerShape(24.dp)
    Box(Modifier.fillMaxWidth().height(92.dp).background(C.glass, shape).border(1.dp, C.edge, shape).padding(horizontal = 10.dp),
        contentAlignment = Alignment.CenterStart) {
        LazyRow(horizontalArrangement = Arrangement.spacedBy(6.dp), verticalAlignment = Alignment.CenterVertically) {
            items(apps, key = { it.pkg }) { a -> AppTile(a, onClick = { Apps.launch(context, a) }, compact = true) }
            if (apps.isEmpty()) item(key = "aide") {
                Text("Favoris : onglet Applis, appui long sur une appli.", style = t(14.sp, FontWeight.Medium, C.dim),
                    modifier = Modifier.padding(start = 10.dp))
            }
        }
    }
}

@OptIn(ExperimentalFoundationApi::class)
@Composable
fun AppTile(a: AppEntry, onClick: () -> Unit, onLong: (() -> Unit)? = null, favorite: Boolean = false, compact: Boolean = false) {
    Column(
        Modifier.width(if (compact) 78.dp else 104.dp)
            .clip18()
            .combinedClickable(onClick = onClick, onLongClick = onLong)
            .padding(vertical = 6.dp),
        horizontalAlignment = Alignment.CenterHorizontally,
    ) {
        Box {
            Image(a.icon, a.label, Modifier.size(if (compact) 48.dp else 60.dp))
            if (favorite) Text("★", style = t(16.sp, FontWeight.Bold, C.amber), modifier = Modifier.align(Alignment.TopEnd))
        }
        Spacer(Modifier.height(4.dp))
        Text(a.label, style = t(if (compact) 12.sp else 13.sp, FontWeight.Medium), maxLines = 1, overflow = TextOverflow.Ellipsis)
    }
}

fun Modifier.clip18() = this.then(Modifier.background(androidx.compose.ui.graphics.Color.Transparent, RoundedCornerShape(18.dp)))
