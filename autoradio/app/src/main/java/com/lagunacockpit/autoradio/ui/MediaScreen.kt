package com.lagunacockpit.autoradio.ui

import android.content.Context
import android.content.Intent
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.aspectRatio
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.height
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.CircleShape
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material.icons.Icons
import androidx.compose.material.icons.rounded.Album
import androidx.compose.material.icons.rounded.Bluetooth
import androidx.compose.material.icons.rounded.LibraryMusic
import androidx.compose.material.icons.rounded.MusicNote
import androidx.compose.material.icons.rounded.Pause
import androidx.compose.material.icons.rounded.PhoneIphone
import androidx.compose.material.icons.rounded.PlayArrow
import androidx.compose.material.icons.rounded.Radio
import androidx.compose.material.icons.rounded.SkipNext
import androidx.compose.material.icons.rounded.SkipPrevious
import androidx.compose.material.icons.rounded.VolumeDown
import androidx.compose.material.icons.rounded.VolumeUp
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableLongStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.draw.clip
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.text.style.TextOverflow
import androidx.compose.ui.unit.Dp
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.ScreenLink
import com.lagunacockpit.autoradio.ScreenLink.Media
import com.lagunacockpit.autoradio.Telemetry
import kotlinx.coroutines.delay

/**
 * Lecture en cours sur l'iPhone, lue par l'écran du tableau de bord (Apple Media Service en Bluetooth),
 * et commandes renvoyées à l'iPhone par le même chemin.
 */
@Composable
fun MediaScreen() {
    val m by ScreenLink.telemetry.collectAsStateWithLifecycle()
    Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(14.dp)) {
        NowPlaying(m, Modifier.weight(1.75f).fillMaxHeight())
        Column(Modifier.weight(1f).fillMaxHeight(), verticalArrangement = Arrangement.spacedBy(14.dp)) {
            PhoneVolume(m, Modifier.fillMaxWidth())
            Sources(Modifier.fillMaxWidth().weight(1f))
        }
    }
}

@Composable
private fun NowPlaying(m: Telemetry?, modifier: Modifier) {
    val linked = m?.iphoneConnected == true
    val hasTrack = linked && m!!.mediaTitle.isNotEmpty()
    Card(modifier, if (m?.mediaApp.isNullOrEmpty()) "Lecture en cours" else m!!.mediaApp, Icons.Rounded.MusicNote, C.cyan) {
        Row(Modifier.fillMaxWidth().weight(1f), verticalAlignment = Alignment.CenterVertically) {
            Cover(hasTrack && m!!.mediaPlaying, Modifier.size(170.dp))
            Spacer(Modifier.width(22.dp))
            Column(Modifier.weight(1f)) {
                when {
                    !linked -> {
                        Text("iPhone non relié", style = t(28.sp, FontWeight.SemiBold))
                        Spacer(Modifier.height(6.dp))
                        Text("L'écran du tableau de bord lit la musique de l'iPhone en Bluetooth. Il se reconnecte tout seul quand l'iPhone est dans la voiture.",
                            style = t(15.sp, color = C.dim))
                    }
                    !hasTrack -> Text("Rien en lecture", style = t(28.sp, FontWeight.SemiBold, C.dim))
                    else -> {
                        Text(m!!.mediaTitle, style = t(30.sp, FontWeight.Bold), maxLines = 2, overflow = TextOverflow.Ellipsis)
                        Spacer(Modifier.height(6.dp))
                        if (m.mediaArtist.isNotEmpty())
                            Text(m.mediaArtist, style = t(20.sp, FontWeight.SemiBold, C.cyan), maxLines = 1, overflow = TextOverflow.Ellipsis)
                        if (m.mediaAlbum.isNotEmpty())
                            Text(m.mediaAlbum, style = t(16.sp, color = C.dim), maxLines = 1, overflow = TextOverflow.Ellipsis)
                    }
                }
            }
        }
        Spacer(Modifier.height(10.dp))
        Progress(m, hasTrack)
        Spacer(Modifier.height(10.dp))
        Row(Modifier.fillMaxWidth(), horizontalArrangement = Arrangement.spacedBy(28.dp, Alignment.CenterHorizontally),
            verticalAlignment = Alignment.CenterVertically) {
            RoundButton(Icons.Rounded.SkipPrevious, "Précédent", 64.dp, linked) { ScreenLink.media(Media.PREVIOUS) }
            RoundButton(if (m?.mediaPlaying == true) Icons.Rounded.Pause else Icons.Rounded.PlayArrow,
                "Lecture / pause", 88.dp, linked, primary = true) { ScreenLink.media(Media.TOGGLE) }
            RoundButton(Icons.Rounded.SkipNext, "Suivant", 64.dp, linked) { ScreenLink.media(Media.NEXT) }
        }
    }
}

/** Pas de pochette par ce chemin (l'iPhone n'envoie que du texte) : un disque aux couleurs de l'appli. */
@Composable
private fun Cover(playing: Boolean, modifier: Modifier) {
    Box(
        modifier.clip(RoundedCornerShape(24.dp))
            .background(Brush.linearGradient(listOf(Color(0xFF123A52), Color(0xFF0B1A26), Color(0xFF2A1A08))))
            .border(1.dp, C.edge, RoundedCornerShape(24.dp)),
        contentAlignment = Alignment.Center,
    ) {
        Icon(Icons.Rounded.Album, null, tint = if (playing) C.cyan else C.faint, modifier = Modifier.fillMaxSize(0.55f))
    }
}

@Composable
private fun Progress(m: Telemetry?, hasTrack: Boolean) {
    // la position avance entre deux relevés de l'écran
    var now by remember { mutableLongStateOf(System.currentTimeMillis()) }
    LaunchedEffect(Unit) { while (true) { delay(500); now = System.currentTimeMillis() } }
    val dur = if (hasTrack) m!!.mediaDuration else 0
    val pos = if (dur > 0) {
        val run = if (m!!.mediaPlaying) ((now - m.receivedAt) / 1000).toInt().coerceAtLeast(0) else 0
        (m.mediaElapsed + run).coerceAtMost(dur)
    } else 0
    Box(Modifier.fillMaxWidth().height(6.dp).clip(CircleShape).background(C.glass)) {
        if (dur > 0) Box(Modifier.fillMaxWidth(pos / dur.toFloat()).fillMaxHeight().background(C.cyan, CircleShape))
    }
    Spacer(Modifier.height(4.dp))
    Row(Modifier.fillMaxWidth()) {
        Text(if (dur > 0) clock(pos) else "", style = t(13.sp, color = C.dim))
        Spacer(Modifier.weight(1f))
        Text(if (dur > 0) clock(dur) else "", style = t(13.sp, color = C.dim))
    }
}

private fun clock(s: Int) = "%d:%02d".format(s / 60, s % 60)

@Composable
private fun RoundButton(icon: ImageVector, name: String, size: Dp, enabled: Boolean, primary: Boolean = false, onClick: () -> Unit) {
    Box(
        Modifier.size(size).clip(CircleShape)
            .background(if (primary) C.cyan.copy(alpha = if (enabled) 0.9f else 0.25f) else C.glass)
            .border(1.dp, if (primary) Color.Transparent else C.edge, CircleShape)
            .clickable(enabled = enabled, onClick = onClick),
        contentAlignment = Alignment.Center,
    ) {
        Icon(icon, name, tint = when { !enabled -> C.faint; primary -> C.bg0; else -> C.text },
            modifier = Modifier.size(size * 0.55f))
    }
}

@Composable
private fun PhoneVolume(m: Telemetry?, modifier: Modifier) {
    val linked = m?.iphoneConnected == true
    val v = m?.phoneVolume ?: -1
    Card(modifier, "Volume iPhone", Icons.Rounded.PhoneIphone, C.blue) {
        Row(verticalAlignment = Alignment.CenterVertically) {
            RoundButton(Icons.Rounded.VolumeDown, "Moins fort", 56.dp, linked) { ScreenLink.media(Media.VOLUME_DOWN) }
            Column(Modifier.weight(1f), horizontalAlignment = Alignment.CenterHorizontally) {
                Text(if (linked && v >= 0) "$v %" else "--", style = t(30.sp, FontWeight.Bold))
                Spacer(Modifier.height(6.dp))
                Box(Modifier.fillMaxWidth(0.8f).height(5.dp).clip(CircleShape).background(C.glass)) {
                    if (linked && v > 0) Box(Modifier.fillMaxWidth(v / 100f).fillMaxHeight().background(C.blue, CircleShape))
                }
            }
            RoundButton(Icons.Rounded.VolumeUp, "Plus fort", 56.dp, linked) { ScreenLink.media(Media.VOLUME_UP) }
        }
    }
}

private class Source(val name: String, val icon: ImageVector, val pkg: String, val activity: String?)
private val SOURCES = listOf(
    Source("Radio", Icons.Rounded.Radio, "com.hzbhd.radioui", null),
    Source("Bluetooth", Icons.Rounded.Bluetooth, "com.hzbhd.btui", "com.hzbhd.btui.A2dpMainActivity"),
    Source("USB", Icons.Rounded.LibraryMusic, "com.hzbhd.ui.media", null),
)

/** Sources de l'autoradio : ouvre l'appli correspondante. */
@Composable
private fun Sources(modifier: Modifier) {
    val context = LocalContext.current
    val list = remember { SOURCES.filter { installed(context, it.pkg) } }
    Card(modifier, "Sources", Icons.Rounded.Radio, C.amber) {
        if (list.isEmpty()) Text("Aucune source de l'autoradio trouvée", style = t(15.sp, color = C.dim))
        Column(Modifier.fillMaxWidth().weight(1f), verticalArrangement = Arrangement.spacedBy(10.dp)) {
            for (s in list) Row(
                Modifier.fillMaxWidth().weight(1f).clip(RoundedCornerShape(18.dp)).background(C.glass)
                    .border(1.dp, C.edge, RoundedCornerShape(18.dp)).clickable { open(context, s) }.padding(horizontal = 18.dp),
                verticalAlignment = Alignment.CenterVertically,
            ) {
                Icon(s.icon, null, tint = C.amber, modifier = Modifier.size(30.dp))
                Spacer(Modifier.width(14.dp))
                Text(s.name, style = t(18.sp, FontWeight.SemiBold))
            }
        }
    }
}

private fun installed(c: Context, pkg: String) =
    runCatching { c.packageManager.getPackageInfo(pkg, 0); true }.getOrDefault(false)

private fun open(c: Context, s: Source) {
    val i = if (s.activity != null) Intent(Intent.ACTION_MAIN).setClassName(s.pkg, s.activity)
    else c.packageManager.getLaunchIntentForPackage(s.pkg)
    runCatching { c.startActivity(i!!.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) }
}
