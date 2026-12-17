package com.lagunacockpit.autoradio.ui

import androidx.compose.animation.core.animateFloatAsState
import androidx.compose.animation.core.tween
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.layout.Box
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.ColumnScope
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.Spacer
import androidx.compose.foundation.layout.padding
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.shape.RoundedCornerShape
import androidx.compose.material3.Icon
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.getValue
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.graphics.Brush
import androidx.compose.ui.graphics.Color
import androidx.compose.ui.graphics.vector.ImageVector
import androidx.compose.ui.text.TextStyle
import androidx.compose.ui.text.font.Font
import androidx.compose.ui.text.font.FontFamily
import androidx.compose.ui.text.font.FontWeight
import androidx.compose.ui.unit.TextUnit
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import com.lagunacockpit.autoradio.R

// mêmes teintes et même police (Barlow) que l'écran du tableau de bord
object C {
    val bg0 = Color(0xFF04070A)
    val bg1 = Color(0xFF0A121A)
    val glass = Color(0x14FFFFFF)
    val glassTop = Color(0x1CFFFFFF)
    val edge = Color(0x1FFFFFFF)
    val card = Color(0xFF0E161D)
    val cardEdge = Color(0xFF22303B)
    val text = Color(0xFFF4F7F9)
    val dim = Color(0xFF8796A3)
    val faint = Color(0xFF4A5864)
    val blue = Color(0xFF3FA9F5)
    val cyan = Color(0xFF3FE0F5)
    val green = Color(0xFF2ED47A)
    val amber = Color(0xFFFFB020)
    val red = Color(0xFFFF4D4D)
}

val Barlow = FontFamily(
    Font(R.font.barlow_regular, FontWeight.Normal),
    Font(R.font.barlow_medium, FontWeight.Medium),
    Font(R.font.barlow_semibold, FontWeight.SemiBold),
    Font(R.font.barlow_bold, FontWeight.Bold),
)
val BarlowCondensed = FontFamily(Font(R.font.barlowcondensed_semibold, FontWeight.SemiBold))

fun t(size: TextUnit, weight: FontWeight = FontWeight.Medium, color: Color = C.text, condensed: Boolean = false) =
    TextStyle(fontFamily = if (condensed) BarlowCondensed else Barlow, fontSize = size, fontWeight = weight, color = color)

val appBackground = Brush.verticalGradient(listOf(C.bg1, C.bg0))

/** Carte translucide « verre ». */
@Composable
fun Card(modifier: Modifier = Modifier, title: String? = null, icon: ImageVector? = null, accent: Color = C.dim,
         content: @Composable ColumnScope.() -> Unit) {
    val shape = RoundedCornerShape(22.dp)
    Column(
        modifier
            .background(Brush.verticalGradient(listOf(C.glassTop, C.glass)), shape)
            .border(1.dp, C.edge, shape)
            .padding(horizontal = 18.dp, vertical = 14.dp)
    ) {
        if (title != null) {
            Row(verticalAlignment = Alignment.CenterVertically) {
                if (icon != null) {
                    Icon(icon, null, tint = accent, modifier = Modifier.size(18.dp))
                    Spacer(Modifier.width(8.dp))
                }
                Label(title)
            }
            Spacer(Modifier.size(6.dp))
        }
        content()
    }
}

@Composable
fun Label(text: String, color: Color = C.dim) =
    Text(text.uppercase(), style = t(13.sp, FontWeight.SemiBold, color), letterSpacing = 1.6.sp)

/** Grand chiffre animé (les valeurs glissent au lieu de sauter). */
@Composable
fun Big(value: Float?, digits: Int, unit: String = "", size: TextUnit = 46.sp, color: Color = C.text) {
    val v by animateFloatAsState(value ?: 0f, tween(450), label = "v")
    Row(verticalAlignment = Alignment.Bottom) {
        Text(if (value == null) "--" else fmt(v, digits), style = t(size, FontWeight.SemiBold, if (value == null) C.faint else color),
            maxLines = 1, softWrap = false)
        if (unit.isNotEmpty()) Text(" $unit", style = t(size * 0.38f, FontWeight.Medium, C.dim), maxLines = 1, softWrap = false,
            modifier = Modifier.padding(bottom = (size.value * 0.16f).dp))
    }
}

@Composable
fun Big(value: String, unit: String = "", size: TextUnit = 46.sp, color: Color = C.text) {
    Row(verticalAlignment = Alignment.Bottom) {
        Text(value, style = t(size, FontWeight.SemiBold, color), maxLines = 1, softWrap = false)
        if (unit.isNotEmpty()) Text(" $unit", style = t(size * 0.38f, FontWeight.Medium, C.dim), maxLines = 1, softWrap = false,
            modifier = Modifier.padding(bottom = (size.value * 0.16f).dp))
    }
}

@Composable
fun Pill(text: String, color: Color, icon: ImageVector? = null) {
    Row(
        Modifier
            .background(color.copy(alpha = 0.14f), RoundedCornerShape(50))
            .border(1.dp, color.copy(alpha = 0.55f), RoundedCornerShape(50))
            .padding(horizontal = 12.dp, vertical = 6.dp),
        verticalAlignment = Alignment.CenterVertically,
    ) {
        if (icon != null) { Icon(icon, null, tint = color, modifier = Modifier.size(16.dp)); Spacer(Modifier.width(6.dp)) }
        Text(text, style = t(14.sp, FontWeight.SemiBold, color))
    }
}

@Composable
fun Dot(color: Color, size: Int = 8) = Box(Modifier.size(size.dp).background(color, RoundedCornerShape(50)))

fun fmt(v: Float, digits: Int = 1): String = String.format(java.util.Locale.FRANCE, "%.${digits}f", v)
fun fmtKm(v: Long): String = String.format(java.util.Locale.FRANCE, "%,d", v).replace(' ', ' ').replace(' ', ' ')
fun duration(seconds: Long): String {
    val h = seconds / 3600
    val m = (seconds % 3600) / 60
    return if (h > 0) "${h} h ${"%02d".format(m)}" else "$m min"
}
fun fuelColor(l: Float) = when {
    l < 8 -> C.red
    l < 15 -> C.amber
    else -> C.green
}
