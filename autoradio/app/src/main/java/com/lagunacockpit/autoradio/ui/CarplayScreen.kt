package com.lagunacockpit.autoradio.ui

import android.annotation.SuppressLint
import android.content.Context
import android.view.MotionEvent
import android.view.SurfaceHolder
import android.view.SurfaceView
import androidx.compose.foundation.background
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxWithConstraints
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.foundation.verticalScroll
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.ArrowDownward
import androidx.compose.material.icons.rounded.ArrowUpward
import androidx.compose.material.icons.rounded.Dashboard
import androidx.compose.material.icons.rounded.Fullscreen
import androidx.compose.material.icons.rounded.FullscreenExit
import androidx.compose.material3.AlertDialog
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.FilledTonalIconButton
import androidx.compose.material3.Icon
import androidx.compose.material3.IconButton
import androidx.compose.material3.IconButtonDefaults
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.key
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.mutableStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.platform.LocalDensity
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.compose.ui.viewinterop.AndroidView
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.CarplayNav
import com.lagunacockpit.autoradio.ScreenLink
import com.lagunacockpit.autoradio.Telemetry
import com.lagunacockpit.autoradio.Weather
import kotlinx.coroutines.delay

/** Blocs possibles du panneau Laguna, à côté de CarPlay. */
private enum class Block(val label: String) {
    SPEED("Vitesse"), ENGINE("Moteur"), FUEL("Carburant"), CONSO("Consommation"), CLOCK("Heure et météo"), MUSIC("Musique")
}

/** Disposition enregistrée : côté de CarPlay, largeur du panneau, blocs dans l'ordre. */
private data class Layout(val carplayRight: Boolean, val panelDp: Int, val blocks: List<Block>) {
    companion object {
        fun load(c: Context): Layout {
            val p = c.getSharedPreferences("carplay", 0)
            val blocks = (p.getString("blocks", null) ?: "SPEED,ENGINE,FUEL").split(',')
                .mapNotNull { runCatching { Block.valueOf(it) }.getOrNull() }
            return Layout(p.getBoolean("right", false), p.getInt("panel", 200), blocks)
        }
    }
    fun save(c: Context) = c.getSharedPreferences("carplay", 0).edit().putBoolean("right", carplayRight)
        .putInt("panel", panelDp).putString("blocks", blocks.joinToString(",") { it.name }).apply()
}

@SuppressLint("ClickableViewAccessibility")
@Composable
fun CarplayScreen() {
    val context = LocalContext.current
    var layout by remember { mutableStateOf(Layout.load(context)) }
    var editing by remember { mutableStateOf(false) }
    var connected by remember { mutableStateOf(CarplayNav.connected()) }
    var sh by remember { mutableStateOf<SurfaceHolder?>(null) }
    var fmtKey by remember { mutableStateOf(0) }
    val full by CarplayNav.fullscreen
    val status by CarplayNav.status.collectAsStateWithLifecycle()
    val t by ScreenLink.telemetry.collectAsStateWithLifecycle()
    val density = LocalDensity.current
    LaunchedEffect(Unit) { CarplayNav.readFormat(); fmtKey++ }
    LaunchedEffect(Unit) {
        while (true) {
            val c = CarplayNav.connected()
            if (c != connected) { connected = c; CarplayNav.readFormat(); fmtKey++ }
            delay(2000)
        }
    }
    LaunchedEffect(sh, connected) {
        val h = sh ?: return@LaunchedEffect
        if (connected) CarplayNav.startMain(h.surface)
    }
    // plein écran ou case : la résolution de CarPlay suit la taille affichée (l'iPhone se reconnecte)
    var firstFull by remember { mutableStateOf(true) }
    LaunchedEffect(full) {
        if (firstFull) { firstFull = false; if (!full) return@LaunchedEffect }
        delay(300); CarplayNav.fitToBox(); delay(1500); fmtKey++
    }
    val aspect = remember(fmtKey) { CarplayNav.MAIN_W.toFloat() / CarplayNav.MAIN_H }

    // ---------------------------------------------------------------- image CarPlay
    val video: @Composable (Modifier) -> Unit = { mod ->
        BoxWithConstraints(mod.clip(RoundedCornerShape(if (full) 0.dp else 18.dp)).background(Color.Black),
            contentAlignment = Alignment.Center) {
            // taille de la case en pixels : sert à calculer la résolution qui la remplit sans bandes
            CarplayNav.boxPx = with(density) { maxWidth.roundToPx() to maxHeight.roundToPx() }
            key(fmtKey) {
                AndroidView(factory = { ctx ->
                    SurfaceView(ctx).apply {
                        holder.setFixedSize(CarplayNav.MAIN_W, CarplayNav.MAIN_H)
                        holder.addCallback(object : SurfaceHolder.Callback {
                            override fun surfaceCreated(h: SurfaceHolder) { sh = h }
                            override fun surfaceChanged(h: SurfaceHolder, f: Int, w: Int, hh: Int) {}
                            override fun surfaceDestroyed(h: SurfaceHolder) { sh = null; CarplayNav.stopMain() }
                        })
                        setOnTouchListener { v, e ->
                            if (e.pointerCount >= 3) CarplayNav.showExit.value = System.currentTimeMillis()
                            val x = (e.x * CarplayNav.MAIN_W / v.width).toInt().coerceIn(0, CarplayNav.MAIN_W - 1)
                            val y = (e.y * CarplayNav.MAIN_H / v.height).toInt().coerceIn(0, CarplayNav.MAIN_H - 1)
                            when (e.actionMasked) {
                                MotionEvent.ACTION_DOWN, MotionEvent.ACTION_MOVE -> CarplayNav.touch(true, x, y)
                                MotionEvent.ACTION_UP, MotionEvent.ACTION_CANCEL -> CarplayNav.touch(false, x, y)
                            }
                            true
                        }
                    }
                }, modifier = Modifier.aspectRatio(aspect, matchHeightConstraintsFirst = maxWidth / maxHeight > aspect))
            }
            if (!connected) Text("Branche l'iPhone en CarPlay", color = C.dim, fontSize = 20.sp)
            if (status.isNotEmpty()) Text(status, color = C.amber, fontSize = 14.sp, modifier = Modifier.align(Alignment.BottomCenter))
        }
    }

    if (full) {
        // plein écran : CarPlay au centre ; dans les bandes de côté, la vitesse et le bouton de retour
        Box(Modifier.fillMaxSize().background(Color.Black)) {
            video(Modifier.fillMaxSize())
            // bouton pour revenir en mode case : apparaît 5 s à l'entrée et quand on touche avec 3 doigts
            val shownAt by CarplayNav.showExit
            var visible by remember { mutableStateOf(true) }
            LaunchedEffect(shownAt) { visible = true; delay(5000); visible = false }
            if (visible) Row(Modifier.align(Alignment.TopCenter).padding(top = 6.dp)
                .clip(RoundedCornerShape(20.dp)).background(Color(0xCC1E2228))
                .clickable { CarplayNav.fullscreen.value = false }.padding(horizontal = 14.dp, vertical = 6.dp),
                verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(6.dp)) {
                Icon(Icons.Rounded.FullscreenExit, null, tint = Color.White, modifier = Modifier.size(22.dp))
                Text("Réduire", color = Color.White, fontSize = 15.sp, fontWeight = FontWeight.Medium)
            }
        }
        return
    }

    Box(Modifier.fillMaxSize()) {
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
        val panel: @Composable () -> Unit = {
            if (layout.panelDp > 0) Column(Modifier.width(layout.panelDp.dp).fillMaxHeight().verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(10.dp)) {
                layout.blocks.forEach { PanelBlock(it, t) }
                Row(horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                    ScreenButton(Icons.Rounded.Fullscreen, "Plein écran") { CarplayNav.fullscreen.value = true }
                    ScreenButton(Icons.Rounded.Dashboard, "Disposition") { editing = true }
                }
            }
        }
        if (layout.carplayRight) panel()
        Box(Modifier.weight(1f).fillMaxHeight()) {
            video(Modifier.fillMaxSize())
            if (layout.panelDp == 0) Column(Modifier.align(if (layout.carplayRight) Alignment.BottomStart else Alignment.BottomEnd).padding(6.dp),
                verticalArrangement = Arrangement.spacedBy(6.dp)) {
                ScreenButton(Icons.Rounded.Fullscreen, "Plein écran") { CarplayNav.fullscreen.value = true }
                ScreenButton(Icons.Rounded.Dashboard, "Disposition") { editing = true }
            }
        }
        if (!layout.carplayRight) panel()
    }

    if (editing) LayoutEditor(layout, onDone = { newLayout ->
        editing = false
        layout = newLayout
        newLayout.save(context)
    }, onFit = {
        // la case a sa nouvelle taille : résolution CarPlay qui la remplit, puis reconnexion de l'iPhone
        CarplayNav.fitToBox(); fmtKey++
    })
    }
}

@Composable
private fun ScreenButton(icon: androidx.compose.ui.graphics.vector.ImageVector, label: String, modifier: Modifier = Modifier,
                         onClick: () -> Unit) {
    FilledTonalIconButton(onClick = onClick, modifier = modifier.padding(4.dp).size(48.dp),
        colors = IconButtonDefaults.filledTonalIconButtonColors(containerColor = Color(0x99000000))) {
        Icon(icon, label, tint = Color.White, modifier = Modifier.size(30.dp))
    }
}

@Composable
private fun PanelBlock(b: Block, tt: Telemetry?) {
    val live = tt?.can == true
    when (b) {
        Block.SPEED -> Card(Modifier.fillMaxWidth(), "Vitesse") {
            Text(if (live) "${tt!!.speed}" else "--", color = C.text, fontSize = 44.sp, fontWeight = FontWeight.Bold)
            Text("km/h", color = C.dim, fontSize = 14.sp)
        }
        Block.ENGINE -> Card(Modifier.fillMaxWidth(), "Moteur") {
            Text(if (live) "${tt!!.rpm} tr/min" else "--", color = C.text, fontSize = 20.sp)
            Text(if (tt?.coolantValid == true) "Eau ${tt.coolant} °C" else "Eau --", color = C.dim, fontSize = 16.sp)
        }
        Block.FUEL -> Card(Modifier.fillMaxWidth(), "Carburant") {
            Text(if (tt?.fuelLevelValid == true) "${tt.fuelLevel.toInt()} L" else "--", color = C.text, fontSize = 24.sp,
                fontWeight = FontWeight.Bold)
            if (tt != null && tt.range > 0) Text("${tt.range.toInt()} km d'autonomie", color = C.dim, fontSize = 14.sp)
        }
        Block.CONSO -> Card(Modifier.fillMaxWidth(), "Consommation") {
            Text(if (tt != null && tt.l100 > 0) "%.1f L/100".format(tt.l100) else "--", color = C.text, fontSize = 22.sp,
                fontWeight = FontWeight.Bold)
        }
        Block.CLOCK -> {
            val w by Weather.current.collectAsStateWithLifecycle()
            var now by remember { mutableStateOf(System.currentTimeMillis()) }
            LaunchedEffect(Unit) { while (true) { now = System.currentTimeMillis(); delay(10_000) } }
            Card(Modifier.fillMaxWidth(), "Heure") {
                Text(java.text.SimpleDateFormat("HH:mm", java.util.Locale.FRANCE).format(java.util.Date(now)),
                    color = C.text, fontSize = 34.sp, fontWeight = FontWeight.Bold)
                w?.let { Text("${Math.round(it.temperature)}° ${it.label}", color = C.dim, fontSize = 15.sp, maxLines = 1) }
            }
        }
        Block.MUSIC -> Card(Modifier.fillMaxWidth(), "Musique") {
            Text(tt?.mediaTitle?.ifEmpty { null } ?: "--", color = C.text, fontSize = 16.sp, maxLines = 2)
            if (!tt?.mediaArtist.isNullOrEmpty()) Text(tt!!.mediaArtist, color = C.dim, fontSize = 14.sp, maxLines = 1)
        }
    }
}

@Composable
private fun LayoutEditor(start: Layout, onDone: (Layout) -> Unit, onFit: () -> Unit) {
    var right by remember { mutableStateOf(start.carplayRight) }
    var width by remember { mutableFloatStateOf(start.panelDp.toFloat()) }
    var order by remember { mutableStateOf(Block.entries.sortedBy { b -> start.blocks.indexOf(b).let { if (it < 0) 99 else it } }) }
    var shown by remember { mutableStateOf(start.blocks.toSet()) }
    var fit by remember { mutableStateOf(true) }
    Box(Modifier.fillMaxSize().background(Color(0xB3000000)).clickable(remember { androidx.compose.foundation.interaction.MutableInteractionSource() }, null) {},
        contentAlignment = Alignment.Center) {
        Column(Modifier.width(560.dp).fillMaxHeight().padding(vertical = 16.dp)
            .background(C.card, RoundedCornerShape(22.dp)).padding(20.dp)) {
            Text("Disposition CarPlay", color = C.text, fontSize = 22.sp, fontWeight = FontWeight.Bold)
            Column(Modifier.weight(1f).padding(vertical = 8.dp).verticalScroll(rememberScrollState()),
                verticalArrangement = Arrangement.spacedBy(8.dp)) {
                Text("CarPlay", color = C.dim, fontSize = 14.sp)
                Choice(listOf("À gauche", "À droite"), if (right) 1 else 0) { right = it == 1 }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Panneau Laguna", color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
                    Text(if (width < 120) "aucun" else "${width.toInt()} dp", color = C.blue, fontSize = 15.sp)
                }
                Slider(value = width, onValueChange = { width = (Math.round(it / 10) * 10).toFloat() }, valueRange = 100f..420f,
                    colors = SliderDefaults.colors(thumbColor = C.blue, activeTrackColor = C.blue))
                Text("Blocs du panneau (ordre de haut en bas)", color = C.dim, fontSize = 14.sp)
                order.forEachIndexed { i, b ->
                    Row(verticalAlignment = Alignment.CenterVertically) {
                        Switch(checked = b in shown, onCheckedChange = { shown = if (it) shown + b else shown - b })
                        Text(b.label, color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f).padding(start = 8.dp))
                        IconButton(onClick = { if (i > 0) order = order.toMutableList().also { l -> l.add(i - 1, l.removeAt(i)) } }) {
                            Icon(Icons.Rounded.ArrowUpward, "Monter", tint = C.dim)
                        }
                        IconButton(onClick = { if (i < order.size - 1) order = order.toMutableList().also { l -> l.add(i + 1, l.removeAt(i)) } }) {
                            Icon(Icons.Rounded.ArrowDownward, "Descendre", tint = C.dim)
                        }
                    }
                }
                Row(verticalAlignment = Alignment.CenterVertically) {
                    Text("Adapter la résolution de CarPlay à la case (CarPlay se reconnecte quelques secondes)",
                        color = C.text, fontSize = 14.sp, modifier = Modifier.weight(1f))
                    Switch(checked = fit, onCheckedChange = { fit = it })
                }
                        }
            Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(10.dp, Alignment.End)) {
                Button(onClick = { onDone(start) }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) {
                    Text("Annuler", color = C.text)
                }
                Button(onClick = {
                    onDone(Layout(right, if (width < 120) 0 else width.toInt(), order.filter { it in shown }))
                    if (fit) onFit()
                }, colors = ButtonDefaults.buttonColors(containerColor = C.blue)) { Text("Valider") }
            }
        }
    }
}
