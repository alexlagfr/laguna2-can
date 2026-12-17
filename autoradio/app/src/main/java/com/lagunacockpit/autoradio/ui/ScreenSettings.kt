package com.lagunacockpit.autoradio.ui

import android.content.Intent
import android.net.Uri
import android.provider.Settings
import androidx.compose.foundation.layout.Arrangement
import androidx.compose.foundation.layout.Column
import androidx.compose.foundation.layout.Row
import androidx.compose.foundation.layout.fillMaxHeight
import androidx.compose.foundation.layout.fillMaxSize
import androidx.compose.foundation.layout.fillMaxWidth
import androidx.compose.foundation.layout.width
import androidx.compose.foundation.layout.size
import androidx.compose.foundation.background
import androidx.compose.foundation.border
import androidx.compose.foundation.clickable
import androidx.compose.foundation.rememberScrollState
import androidx.compose.foundation.verticalScroll
import androidx.compose.material3.Button
import androidx.compose.material3.ButtonDefaults
import androidx.compose.material3.Slider
import androidx.compose.material3.SliderDefaults
import androidx.compose.material3.Switch
import androidx.compose.material3.Text
import androidx.compose.runtime.Composable
import androidx.compose.runtime.LaunchedEffect
import androidx.compose.runtime.getValue
import androidx.compose.runtime.mutableFloatStateOf
import androidx.compose.runtime.remember
import androidx.compose.runtime.setValue
import androidx.compose.runtime.mutableStateOf
import androidx.compose.material3.OutlinedTextField
import androidx.compose.foundation.text.KeyboardOptions
import androidx.compose.ui.text.input.KeyboardType
import androidx.compose.ui.Alignment
import androidx.compose.ui.Modifier
import androidx.compose.ui.platform.LocalContext
import androidx.compose.ui.unit.dp
import androidx.compose.ui.unit.sp
import androidx.lifecycle.compose.collectAsStateWithLifecycle
import com.lagunacockpit.autoradio.ScreenLink
import org.json.JSONObject

private val PAGES = listOf("Accueil", "Conduite", "Voiture", "Carburant")
private val THEMES = listOf("Jaune RS", "Bleu Alpine", "Rouge Trophy", "Cyan")

private val SECTIONS = listOf("Affichage", "Pages", "Bandeau du haut", "Conduite", "Alertes", "Autoradio")
private val TOP_LEFT = listOf("Auto", "Heure", "Température", "Nom", "Rien")
private val TOP_RIGHT = listOf("Kilométrage", "Trajet", "Autonomie", "Température", "Rien")
private val PALETTE = listOf(0xFF7800, 0xFFCD00, 0x1E96FF, 0xFF372D, 0x00E6F0, 0x28DE78, 0xB45AFF,
    0xFF3CB4, 0xFFFFFF, 0xA0FF00, 0xFF5A00, 0x5A78FF)

@Composable
fun ScreenSettings() {
    val s by ScreenLink.settings.collectAsStateWithLifecycle()
    val state by ScreenLink.state.collectAsStateWithLifecycle()
    val error by ScreenLink.lastError.collectAsStateWithLifecycle()
    val t by ScreenLink.telemetry.collectAsStateWithLifecycle()
    var section by androidx.compose.runtime.saveable.rememberSaveable { mutableStateOf(0) }
    LaunchedEffect(state) { if (state == ScreenLink.State.CONNECTED) ScreenLink.refreshSettings() }

    Column(Modifier.fillMaxSize(), verticalArrangement = Arrangement.spacedBy(10.dp)) {
        Choice(SECTIONS, section) { section = it }
        if (s == null && section != 5) {
            Card(Modifier.fillMaxWidth(), "Écran du tableau de bord") {
                Text(when (state) {
                    ScreenLink.State.NO_DEVICE -> "Écran non branché en USB"
                    ScreenLink.State.NO_PERMISSION -> "Autorise l'accès USB dans la fenêtre d'Android"
                    ScreenLink.State.ERROR -> "Erreur : $error"
                    else -> "Lecture des réglages…"
                }, color = C.dim, fontSize = 17.sp)
            }
            return@Column
        }
        val j = s ?: JSONObject()
        if (s != null && !j.has("accentColor")) Card(Modifier.fillMaxWidth()) {
            Text("L'écran a un ancien firmware : une partie des réglages est cachée. Mets-le à jour voiture à l'arrêt (onglet Autoradio).",
                color = C.amber, fontSize = 15.sp)
        }
        Row(Modifier.fillMaxSize(), horizontalArrangement = Arrangement.spacedBy(12.dp)) {
            val left = Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState())
            val right = Modifier.weight(1f).fillMaxHeight().verticalScroll(rememberScrollState())
            val sp = Arrangement.spacedBy(12.dp)
            when (section) {
                0 -> {
                    Column(left, verticalArrangement = sp) { ColorCard(j) }  // « Perso » ignoré par un ancien firmware
                    Column(right, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Luminosité") {
                            Setting(j, "brightness", "Jour", 10f, 100f, "%")
                            Setting(j, "brightnessLightsOn", "Phares allumés", 5f, 100f, "%")
                        }
                        Card(Modifier.fillMaxWidth(), "Cadre (zone cachée par la casquette)") {
                            Setting(j, "marginLeft", "Gauche", 0f, 120f, "px")
                            Setting(j, "marginRight", "Droite", 0f, 120f, "px")
                            Setting(j, "marginTop", "Haut", 0f, 100f, "px")
                            Setting(j, "marginBottom", "Bas", 0f, 100f, "px")
                        }
                    }
                }
                1 -> {
                    Column(left, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Page affichée") {
                            Choice(PAGES, t?.page ?: j.optInt("activePage")) { ScreenLink.showPage(it) }
                        }
                        Card(Modifier.fillMaxWidth(), "Page au démarrage") {
                            Choice(PAGES, j.optInt("startPage")) { ScreenLink.changeSettings(mapOf("startPage" to it)) }
                        }
                        if (j.has("pageMask")) Card(Modifier.fillMaxWidth(), "Pages du bouton du volant") {
                            val mask = j.optInt("pageMask", 15)
                            PAGES.forEachIndexed { i, name ->
                                Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                                    Text(name, color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
                                    Switch(checked = mask and (1 shl i) != 0, onCheckedChange = {
                                        val m = if (it) mask or (1 shl i) else mask and (1 shl i).inv()
                                        if (m != 0) ScreenLink.changeSettings(mapOf("pageMask" to m))
                                    })
                                }
                            }
                            Text("La page de démarrage reste toujours dans la liste.", color = C.dim, fontSize = 13.sp)
                        }
                    }
                    Column(right, verticalArrangement = sp) {
                        if (j.has("homeSlots")) Card(Modifier.fillMaxWidth(), "Accueil : 4 indicateurs du bas") { Slots(j, "homeSlots", 4) }
                        Card(Modifier.fillMaxWidth(), "Conduite : 6 cases autour du compte-tours") {
                            Slots(j, "gaugeSlots", 6, listOf("Gauche haut", "Gauche milieu", "Gauche bas",
                                "Droite haut", "Droite milieu", "Droite bas"))
                        }
                        Card(Modifier.fillMaxWidth(), "Page Voiture (3D)") {
                            Toggle(j, "roadAnim", "Route et roues qui défilent en roulant")
                            Setting(j, "rearViewKmh", "Vue arrière au-dessus de (0 = jamais)", 0f, 130f, "km/h", 5)
                        }
                    }
                }
                2 -> {
                    Column(left, verticalArrangement = sp) {
                        if (j.has("topLeft")) Card(Modifier.fillMaxWidth(), "Coin gauche") {
                            Choice(TOP_LEFT, j.optInt("topLeft")) { ScreenLink.changeSettings(mapOf("topLeft" to it)) }
                            Text("Auto : l'heure, sauf sur l'accueil où elle est déjà en grand (température extérieure, ou le nom).",
                                color = C.dim, fontSize = 13.sp)
                            var name by remember(j) { mutableStateOf(j.optString("carName")) }
                            Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(8.dp)) {
                                OutlinedTextField(value = name, onValueChange = { if (it.length <= 15) name = it }, singleLine = true,
                                    label = { Text("Nom de la voiture") }, modifier = Modifier.weight(1f))
                                Button(onClick = { ScreenLink.changeSettings(mapOf("carName" to name.trim())) },
                                    colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("OK", color = C.text) }
                            }
                        }
                        if (j.has("topRight")) Card(Modifier.fillMaxWidth(), "Coin droit") {
                            Choice(TOP_RIGHT, j.optInt("topRight")) { ScreenLink.changeSettings(mapOf("topRight" to it)) }
                        }
                    }
                    Column(right, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Centre") {
                            Toggle(j, "shiftLights", "Rampe de passage de rapport")
                            Setting(j, "warnOffset", "Rampe orange avant le passage", 0f, 2000f, "tr/min", 100)
                            Toggle(j, "popupVolume", "Volume de l'autoradio")
                            Toggle(j, "popupBelt", "Ceinture bouclée / débouclée")
                            Toggle(j, "popupLock", "Verrouillage des portes")
                            Setting(j, "toastSec", "Durée de ces bandeaux", 0f, 100f, "", 5, shown = { if (it == 0) "jamais" else "%.1f s".format(it / 10f) })
                        }
                    }
                }
                3 -> {
                    Column(left, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Compte-tours") {
                            Setting(j, "shiftRpm", "Passage de rapport", 2000f, 7000f, "tr/min", 100)
                            Setting(j, "redlineRpm", "Zone rouge", 4000f, 7000f, "tr/min", 100)
                            Setting(j, "adviceRpm", "Conseil de rapport (0 = arrêt)", 0f, 4500f, "tr/min", 100)
                            Setting(j, "coldRpm", "Limite moteur froid (0 = arrêt)", 0f, 5000f, "tr/min", 100)
                            Setting(j, "coldTemp", "Moteur froid sous", 30f, 90f, "°C")
                        }
                        GearsCard(j)
                    }
                    Column(right, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Carburant") {
                            Setting(j, "tankL", "Contenance du réservoir", 30f, 120f, "L")
                            Setting(j, "fuelAmber", "Orange sous", 0f, 40f, "L")
                            Setting(j, "fuelRed", "Rouge sous", 0f, 30f, "L")
                            Setting(j, "fuelUl", "Étalonnage (µL par pas)", 40f, 160f, "µL")
                            Text("Étalonnage : nouvelle valeur = valeur × conso du combiné ÷ conso de l'écran, après 20 km au moins.",
                                color = C.dim, fontSize = 13.sp)
                        }
                        if (j.has("hotTemp")) Card(Modifier.fillMaxWidth(), "Température d'eau") {
                            Setting(j, "hotTemp", "Témoin rouge au-dessus de", 90f, 130f, "°C")
                        }
                    }
                }
                4 -> {
                    Column(left, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Fenêtres 3D") {
                            Toggle(j, "popupDoors", "Ouvrants")
                            Toggle(j, "popupReverse", "Marche arrière")
                            Toggle(j, "popupLights", "Feux")
                            Setting(j, "lightsSec", "Durée de la fenêtre des feux", 0f, 100f, "", 5, shown = { if (it == 0) "jamais" else "%.1f s".format(it / 10f) })
                        }
                    }
                    Column(right, verticalArrangement = sp) {
                        Card(Modifier.fillMaxWidth(), "Sécurité et trajet") {
                            Toggle(j, "safetyAlerts", "Alertes en roulant (frein à main, porte, ceinture)")
                            Toggle(j, "tripSummary", "Résumé du trajet à l'arrêt")
                            Button(onClick = { ScreenLink.resetConsumption() },
                                colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Remettre la consommation à zéro", color = C.text) }
                        }
                    }
                }
                else -> {
                    Column(left, verticalArrangement = sp) { AutoradioCard() }
                    Column(right, verticalArrangement = sp) { TetheringCard(); HassCard() }
                }
            }
        }
    }
}

/** Couleur de l'écran : les 4 thèmes, ou une couleur libre (thème 4). */
@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
private fun ColorCard(j: JSONObject) {
    val theme = j.optInt("themeIndex")
    Card(Modifier.fillMaxWidth(), "Couleur de l'écran") {
        Choice(if (j.has("accentColor")) THEMES + "Perso" else THEMES, theme) { ScreenLink.changeSettings(mapOf("themeIndex" to it)) }
        if (!j.has("accentColor")) return@Card
        val rgb = j.optInt("accentColor", 0xFF7800)
        var r by remember(j) { mutableFloatStateOf(((rgb shr 16) and 255).toFloat()) }
        var g by remember(j) { mutableFloatStateOf(((rgb shr 8) and 255).toFloat()) }
        var b by remember(j) { mutableFloatStateOf((rgb and 255).toFloat()) }
        fun send(c: Int) = ScreenLink.changeSettings(mapOf("themeIndex" to 4, "accentColor" to c))
        Text("Couleur perso", color = C.text, fontSize = 15.sp)
        androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(8.dp),
            verticalArrangement = Arrangement.spacedBy(8.dp)) {
            PALETTE.forEach { c ->
                androidx.compose.foundation.layout.Box(Modifier.size(44.dp)
                    .background(androidx.compose.ui.graphics.Color(0xFF000000.toInt() or c), androidx.compose.foundation.shape.CircleShape)
                    .border(if (theme == 4 && c == rgb) 3.dp else 1.dp, if (theme == 4 && c == rgb) C.text else C.edge,
                        androidx.compose.foundation.shape.CircleShape)
                    .clickable { send(c) })
            }
        }
        val cur = (r.toInt() shl 16) or (g.toInt() shl 8) or b.toInt()
        Row(verticalAlignment = Alignment.CenterVertically, horizontalArrangement = Arrangement.spacedBy(10.dp)) {
            androidx.compose.foundation.layout.Box(Modifier.size(width = 60.dp, height = 28.dp)
                .background(androidx.compose.ui.graphics.Color(0xFF000000.toInt() or cur), androidx.compose.foundation.shape.RoundedCornerShape(8.dp)))
            Text("Réglage fin", color = C.dim, fontSize = 14.sp)
        }
        listOf("Rouge" to 0, "Vert" to 1, "Bleu" to 2).forEach { (name, k) ->
            val v = when (k) { 0 -> r; 1 -> g; else -> b }
            Row(verticalAlignment = Alignment.CenterVertically) {
                Text(name, color = C.text, fontSize = 14.sp, modifier = Modifier.width(60.dp))
                Slider(value = v, onValueChange = { when (k) { 0 -> r = it; 1 -> g = it; else -> b = it } },
                    onValueChangeFinished = { send((r.toInt() shl 16) or (g.toInt() shl 8) or b.toInt()) },
                    valueRange = 0f..255f, modifier = Modifier.weight(1f),
                    colors = SliderDefaults.colors(thumbColor = C.blue, activeTrackColor = C.blue))
            }
        }
    }
}

/** Choix du capteur affiché dans chaque case. */
@Composable
private fun Slots(j: JSONObject, key: String, count: Int, names: List<String>? = null) {
    val slots = j.optJSONArray(key) ?: return
    val list = j.optJSONArray("sensors") ?: return
    val sensors = (0 until list.length()).map { list.getJSONObject(it) }.map { it.getInt("id") to it.getString("name") }
    for (i in 0 until minOf(count, slots.length())) {
        var open by remember { mutableStateOf(false) }
        val cur = slots.getInt(i)
        Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
            Text(names?.getOrNull(i) ?: "Case ${i + 1}", color = C.dim, fontSize = 14.sp, modifier = Modifier.width(130.dp))
            androidx.compose.foundation.layout.Box(Modifier.weight(1f)) {
                Button(onClick = { open = true }, modifier = Modifier.fillMaxWidth(),
                    colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) {
                    Text(sensors.firstOrNull { it.first == cur }?.second?.replace("—", "Rien") ?: "—", color = C.text, maxLines = 1)
                }
                androidx.compose.material3.DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                    sensors.forEach { (id, name) ->
                        androidx.compose.material3.DropdownMenuItem(text = { Text(if (name == "—") "Rien" else name) }, onClick = {
                            open = false
                            val a = org.json.JSONArray()
                            for (k in 0 until slots.length()) a.put(if (k == i) id else slots.getInt(k))
                            ScreenLink.changeSettings(mapOf(key to a))
                        })
                    }
                }
            }
        }
    }
}

/** Régime de chaque rapport à sa vitesse de référence (sert à deviner le rapport engagé). */
@Composable
private fun GearsCard(j: JSONObject) {
    val rpm = j.optJSONArray("gearRpm") ?: return
    val spd = j.optJSONArray("gearSpeed") ?: return
    Card(Modifier.fillMaxWidth(), "Rapports de boîte") {
        Text("En roulant (8 km/h au moins), rapport engagé : appuie sur son bouton pour l'enregistrer.",
            color = C.dim, fontSize = 13.sp)
        for (i in 0 until rpm.length()) {
            val v = rpm.getInt(i)
            Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
                Text("${i + 1}", color = C.text, fontSize = 18.sp, modifier = Modifier.width(28.dp))
                Text(if (v > 0) "$v tr/min à ${spd.optInt(i)} km/h" else "absent", color = if (v > 0) C.text else C.dim,
                    fontSize = 15.sp, modifier = Modifier.weight(1f))
                Button(onClick = {
                    ScreenLink.request("POST", "/api/gear/calibrate?g=${i + 1}")
                    ScreenLink.refreshSettings()
                }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge),
                    contentPadding = androidx.compose.foundation.layout.PaddingValues(horizontal = 12.dp, vertical = 4.dp)) {
                    Text("Enregistrer", color = C.text, fontSize = 14.sp)
                }
            }
        }
    }
}

@Composable
private fun TetheringCard() {
    val context = LocalContext.current
    val T = com.lagunacockpit.autoradio.Tethering
    val status by T.status.collectAsStateWithLifecycle()
    var on by remember { mutableStateOf(T.enabled(context)) }
    var name by remember { mutableStateOf(T.phoneName(context)) }
    var open by remember { mutableStateOf(false) }
    Card(Modifier.fillMaxWidth(), "Internet par l'iPhone (Bluetooth)") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Se connecter tout seul au partage de connexion", color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
            Switch(checked = on, onCheckedChange = { on = it; T.configure(context, name, it) })
        }
        androidx.compose.foundation.layout.Box {
            Button(onClick = { open = true }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) {
                Text("Téléphone : $name", color = C.text)
            }
            androidx.compose.material3.DropdownMenu(expanded = open, onDismissRequest = { open = false }) {
                T.bonded().forEach { n ->
                    androidx.compose.material3.DropdownMenuItem(text = { Text(n) }, onClick = {
                        open = false; name = n; T.configure(context, n, on)
                    })
                }
            }
        }
        Text("Sur l'iPhone : Partage de connexion > « Autoriser d'autres utilisateurs ».", color = C.dim, fontSize = 13.sp)
        if (status.isNotEmpty()) Text(status, color = if (status.startsWith("Connecté")) C.green else C.amber, fontSize = 14.sp)
    }
}

@Composable
private fun AutoradioCard() {
    val context = LocalContext.current
    Card(Modifier.fillMaxWidth(), "Autoradio") {
                Text("Pour que cette appli soit l'écran d'accueil : choisis « Laguna » comme appli d'accueil.",
                    color = C.dim, fontSize = 14.sp)
                Button(onClick = { context.startActivity(Intent(Settings.ACTION_HOME_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK)) },
                    colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Choisir l'appli d'accueil", color = C.text) }
                Button(onClick = {
                    context.startActivity(Intent(Settings.ACTION_REQUEST_IGNORE_BATTERY_OPTIMIZATIONS,
                        Uri.parse("package:" + context.packageName)).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Ne jamais mettre en veille", color = C.text) }
                Text("Volume sur l'écran : ${com.lagunacockpit.autoradio.Volume.status}", color = C.dim, fontSize = 14.sp)
                Button(onClick = {
                    context.startActivity(Intent(Settings.ACTION_ACCESSIBILITY_SETTINGS).addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
                }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Activer la lecture du volume (accessibilité)", color = C.text) }
                Text("Écran du tableau de bord", color = C.text, fontSize = 15.sp)
                val otaState by ScreenLink.ota.collectAsStateWithLifecycle()
                val bundled = remember { runCatching { context.assets.open("firmware.txt").bufferedReader().readText().trim() }.getOrNull() }
                Button(onClick = { ScreenLink.rebootScreen() },
                    colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Redémarrer l'écran", color = C.text) }
                if (bundled != null) Button(onClick = {
                    val f = java.io.File(context.cacheDir, "firmware.bin")
                    context.assets.open("firmware.bin").use { i -> f.outputStream().use { i.copyTo(it) } }
                    ScreenLink.updateFirmware(f)
                }, colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Mettre à jour l'écran ($bundled)", color = C.text) }
                if (otaState.isNotEmpty()) Text("Mise à jour : $otaState", color = C.dim, fontSize = 14.sp)
                Button(onClick = { ScreenLink.syncClock() },
                    colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Envoyer l'heure à l'écran", color = C.text) }
    }
}

@OptIn(androidx.compose.foundation.layout.ExperimentalLayoutApi::class)
@Composable
internal fun Choice(options: List<String>, selected: Int, onPick: (Int) -> Unit) {
    androidx.compose.foundation.layout.FlowRow(horizontalArrangement = Arrangement.spacedBy(6.dp),
        verticalArrangement = Arrangement.spacedBy(6.dp)) {
        options.forEachIndexed { i, name ->
            Button(onClick = { onPick(i) },
                contentPadding = androidx.compose.foundation.layout.PaddingValues(horizontal = 14.dp, vertical = 8.dp),
                colors = ButtonDefaults.buttonColors(containerColor = if (i == selected) C.blue else C.cardEdge)) {
                Text(name, color = C.text, maxLines = 1, softWrap = false)
            }
        }
    }
}

@Composable
private fun Setting(j: JSONObject, key: String, name: String, min: Float, max: Float, unit: String, step: Int = 1,
                    shown: (Int) -> String = { "$it $unit" }) {
    if (!j.has(key)) return     // réglage inconnu du firmware de l'écran (pas encore mis à jour)
    var v by remember(j) { mutableFloatStateOf(j.optDouble(key, min.toDouble()).toFloat()) }
    Row(verticalAlignment = Alignment.CenterVertically) {
        Text(name, color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Text(shown(v.toInt()), color = C.blue, fontSize = 15.sp)
    }
    Slider(
        value = v,
        onValueChange = { v = (Math.round(it / step) * step).toFloat() },
        onValueChangeFinished = { ScreenLink.changeSettings(mapOf(key to v.toInt())) },
        valueRange = min..max,
        colors = SliderDefaults.colors(thumbColor = C.blue, activeTrackColor = C.blue),
    )
}

@Composable
private fun Toggle(j: JSONObject, key: String, name: String) {
    if (!j.has(key)) return
    Row(Modifier.fillMaxWidth(), verticalAlignment = Alignment.CenterVertically) {
        Text(name, color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
        Switch(checked = j.optBoolean(key), onCheckedChange = { ScreenLink.changeSettings(mapOf(key to it)) })
        androidx.compose.foundation.layout.Spacer(Modifier.width(4.dp))
    }
}

@Composable
private fun HassCard() {
    val context = LocalContext.current
    val H = com.lagunacockpit.autoradio.Hass
    val status by H.status.collectAsStateWithLifecycle()
    val last by H.lastSent.collectAsStateWithLifecycle()
    var url by remember { mutableStateOf(H.url(context)) }
    var token by remember { mutableStateOf(H.token(context)) }
    var on by remember { mutableStateOf(H.enabled(context)) }
    Card(Modifier.fillMaxWidth(), "Home Assistant") {
        Row(verticalAlignment = Alignment.CenterVertically) {
            Text("Envoyer le suivi de la voiture", color = C.text, fontSize = 15.sp, modifier = Modifier.weight(1f))
            Switch(checked = on, onCheckedChange = { on = it; H.configure(context, url, token, it) })
        }
        OutlinedTextField(value = url, onValueChange = { url = it.trim() }, singleLine = true, label = { Text("Adresse") },
            modifier = Modifier.fillMaxWidth(), keyboardOptions = KeyboardOptions(keyboardType = KeyboardType.Uri))
        OutlinedTextField(value = token, onValueChange = { token = it.trim() }, singleLine = true, label = { Text("Jeton longue durée") },
            modifier = Modifier.fillMaxWidth(),
            visualTransformation = androidx.compose.ui.text.input.PasswordVisualTransformation())
        Button(onClick = { H.configure(context, url, token, on) },
            colors = ButtonDefaults.buttonColors(containerColor = C.cardEdge)) { Text("Enregistrer", color = C.text) }
        if (last > 0) Text("Dernier envoi : " + java.text.SimpleDateFormat("HH:mm:ss", java.util.Locale.FRANCE)
            .format(java.util.Date(last)), color = C.dim, fontSize = 14.sp)
        if (status.isNotEmpty()) Text(status, color = if (status == "Connecté") C.green else C.amber, fontSize = 14.sp)
    }
}
