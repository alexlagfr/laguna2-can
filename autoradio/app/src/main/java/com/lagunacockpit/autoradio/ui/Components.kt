package com.lagunacockpit.autoradio.ui

import android.view.TextureView
import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.Canvas
import androidx.compose.foundation.gestures.detectDragGestures
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.BoxScope
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.runtime.Composable
import androidx.compose.ui.unit.sp
import androidx.compose.ui.unit.dp
import androidx.compose.material3.Text
import androidx.compose.foundation.layout.padding
import androidx.compose.runtime.collectAsState
import androidx.compose.runtime.DisposableEffect
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.remember
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.geometry.Offset
import androidx.compose.ui.geometry.Size
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.Path
import androidx.compose.ui.graphics.StrokeCap
import androidx.compose.ui.graphics.drawscope.Stroke
import androidx.compose.ui.input.pointer.pointerInput
import androidx.compose.ui.viewinterop.AndroidView
import com.lagunacockpit.autoradio.CarScene
import com.lagunacockpit.autoradio.CarViewer
import androidx.compose.foundation.gestures.detectTransformGestures
import androidx.compose.ui.graphics.toArgb
import com.lagunacockpit.autoradio.Telemetry

/** Anneau de jauge (270°) animé, dégradé de couleur. */
@Composable
fun Ring(fraction: Float, color: Color, modifier: Modifier = Modifier, stroke: Float = 14f,
         content: @Composable BoxScope.() -> Unit = {}) {
    val f by animateFloatAsState(fraction.coerceIn(0f, 1f), tween(700), label = "ring")
    Box(modifier, contentAlignment = Alignment.Center) {
        Canvas(Modifier.fillMaxSize()) {
            val s = Stroke(stroke * density / 2, cap = StrokeCap.Round)
            val pad = s.width / 2 + 2
            val sz = Size(size.minDimension - pad * 2, size.minDimension - pad * 2)
            val tl = Offset((size.width - sz.width) / 2, (size.height - sz.height) / 2)
            drawArc(Color(0x22FFFFFF), 135f, 270f, false, tl, sz, style = s)
            if (f > 0.002f) drawArc(Brush.sweepGradient(listOf(color.copy(alpha = 0.55f), color, color.copy(alpha = 0.55f))),
                135f, 270f * f, false, tl, sz, style = s)
        }
        content()
    }
}

/** Petite courbe (consommation des dernières minutes). */
@Composable
fun Sparkline(values: List<Float>, color: Color, modifier: Modifier = Modifier) {
    Canvas(modifier) {
        if (values.size < 2) return@Canvas
        val max = (values.maxOrNull() ?: 1f).coerceAtLeast(1f) * 1.15f
        val step = size.width / (values.size - 1)
        val line = Path()
        values.forEachIndexed { i, v ->
            val x = i * step
            val y = size.height * (1 - v / max)
            if (i == 0) line.moveTo(x, y) else line.lineTo(x, y)
        }
        val fill = Path().apply { addPath(line); lineTo(size.width, size.height); lineTo(0f, size.height); close() }
        drawPath(fill, Brush.verticalGradient(listOf(color.copy(alpha = 0.35f), Color.Transparent)))
        drawPath(line, color, style = Stroke(2.5f * density, cap = StrokeCap.Round))
    }
}

/** La voiture en 3D ; glisser le doigt la fait tourner. */
@Composable
fun CarView(t: Telemetry?, modifier: Modifier = Modifier) {
    LaunchedEffect(t) { CarScene.update(t) }
    val manual by CarScene.manualOn.collectAsState()
    Box(modifier) {
        AndroidView(
            factory = { ctx -> CarViewer(ctx, C.bg1.toArgb() and 0xFFFFFF, C.bg0.toArgb() and 0xFFFFFF, 0xFFC400) },
            modifier = Modifier.fillMaxSize().pointerInput(Unit) {
                detectTransformGestures { _, pan, zoom, _ -> CarScene.drag(pan.x, pan.y, zoom) }
            },
        )
        // la voiture reste où on l'a laissée : ce bouton remet la vue automatique de l'écran
        if (manual) androidx.compose.material3.Surface(
            onClick = { CarScene.autoView() },
            shape = androidx.compose.foundation.shape.RoundedCornerShape(50),
            color = Color(0xCC1B2430),
            modifier = Modifier.align(Alignment.BottomEnd).padding(10.dp),
        ) {
            Text("Vue auto", color = C.text, fontSize = 14.sp,
                modifier = Modifier.padding(horizontal = 14.dp, vertical = 7.dp))
        }
    }
}
