package com.lagunacockpit.autoradio

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.database.ContentObserver
import android.media.AudioManager
import android.net.Uri
import android.os.Handler
import android.os.Looper
import android.provider.Settings
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext
import org.json.JSONArray
import org.json.JSONObject
import java.text.SimpleDateFormat
import java.util.Date
import java.util.Locale
import kotlin.math.roundToInt

/**
 * Volume de l'autoradio recopié sur l'écran du tableau de bord (0 à 40).
 *
 * Sur ces autoradios, le son est souvent réglé par la puce de la façade (MCU) et pas par Android :
 * on surveille donc toutes les sources possibles et on retient la première qui bouge :
 *  - les flux audio d'Android (musique, système, appels...) ;
 *  - les réglages internes dont le nom contient « vol » (tables system, global, secure) ;
 *  - les propriétés système dont le nom contient « vol ».
 * Ce qui bouge est envoyé à Home Assistant (sensor.laguna_diag_volume) pour savoir quelle source sert.
 */
object Volume {
    const val SCALE = 40
    private const val PREFS = "volume"

    private class Value(val raw: Int, val max: Int)   // max 0 : inconnu

    private var source: String? = null
    private val events = ArrayDeque<String>()
    @Volatile private var wake = false
    private var appContext: Context? = null
    private var lastDiagAt = 0L
    private var lastScreen = -1
    // noms qui peuvent désigner le volume ; les autres changements ne servent qu'au diagnostic
    private val volumeName = Regex("vol|sound|audio|gain|level|bhd|mcu", RegexOption.IGNORE_CASE)
    // ce qui bouge tout seul pendant les 20 premières secondes est ignoré (horloges, compteurs...)
    private val noisy = HashSet<String>()
    private var startedAt = 0L
    @Volatile var status = "en attente d'un changement de volume"
        private set

    @Volatile private var logActive = false

    /**
     * Autoradios HZBHD : le service audio écrit « audio.Volume: N » (0..40) dans le journal à chaque cran.
     * Il faut la permission READ_LOGS, accordée une fois par adb (pm grant ... android.permission.READ_LOGS).
     */
    private fun logWatch(c: Context) {
        if (c.checkSelfPermission(android.Manifest.permission.READ_LOGS) != android.content.pm.PackageManager.PERMISSION_GRANTED) return
        Thread({
            val volRe = Regex("""audio\.Volume: (\d+)""")
            val maxRe = Regex("""audio\.VolumeMax = (\d+)""")
            var max = SCALE
            while (true) {
                runCatching {
                    val p = Runtime.getRuntime().exec(arrayOf("logcat", "-v", "raw", "-T", "1", "-e", "audio\\.Volume"))
                    val opened = System.currentTimeMillis()
                    logActive = true
                    p.inputStream.bufferedReader().forEachLine { l ->
                        maxRe.find(l)?.let { max = it.groupValues[1].toInt().coerceAtLeast(1) }
                        val v = volRe.find(l)?.groupValues?.get(1)?.toIntOrNull() ?: return@forEachLine
                        if (v > max || System.currentTimeMillis() - opened < 1500) return@forEachLine   // ancienne ligne, ou code interne
                        val shown = (v * SCALE / max.toFloat()).roundToInt()
                        ScreenLink.sendVolume(shown, SCALE)
                        status = "journal de l'autoradio → $shown/40"
                        source = "journal"
                    }
                    p.destroy()
                }
                logActive = false
                Thread.sleep(3000)
            }
        }, "volume-journal").apply { isDaemon = true; start() }
    }

    suspend fun watch(context: Context) {
        val c = context.applicationContext
        appContext = c
        startedAt = System.currentTimeMillis()
        val prefs = c.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        source = prefs.getString("source", null)
        val am = c.getSystemService(AudioManager::class.java)

        // réveils immédiats : réglages modifiés, annonce de changement de volume
        val main = Handler(Looper.getMainLooper())
        val observer = object : ContentObserver(main) { override fun onChange(selfChange: Boolean, uri: Uri?) { wake = true } }
        for (u in listOf(Settings.System.CONTENT_URI, Settings.Global.CONTENT_URI, Settings.Secure.CONTENT_URI))
            runCatching { c.contentResolver.registerContentObserver(u, true, observer) }
        val receiver = object : BroadcastReceiver() { override fun onReceive(ctx: Context, i: Intent) { wake = true } }
        runCatching { c.registerReceiver(receiver, IntentFilter("android.media.VOLUME_CHANGED_ACTION")) }

        logWatch(c)
        var last = withContext(Dispatchers.IO) { snapshot(c, am, true) }
        lastCur = last
        diag(c, last, initial = true)
        // le journal suffit : pas besoin de relire flux et réglages en boucle
        while (logActive || c.checkSelfPermission(android.Manifest.permission.READ_LOGS) == android.content.pm.PackageManager.PERMISSION_GRANTED) {
            delay(60_000)
            if (logActive) { lastCur = emptyMap(); diag(c, emptyMap(), initial = false) }
        }
        var lastProps = 0L
        var lastDiag = 0L
        while (true) {
            for (i in 0 until 6) { if (wake) break; delay(50) }    // 4 fois par seconde au moins
            wake = false
            val now = System.currentTimeMillis()
            val withProps = now - lastProps > 1000
            if (withProps) lastProps = now
            val cur = withContext(Dispatchers.IO) { snapshot(c, am, withProps) }
            val moved = cur.keys.filter { k -> last[k] != null && cur[k]!!.raw != last[k]!!.raw }
            if (now - startedAt < 20_000) { noisy += moved; last = if (withProps) cur else cur + last.filterKeys { it.startsWith("prop") && it !in cur }; continue }
            val changed = moved.filter { it !in noisy }
            if (changed.isNotEmpty()) {
                val time = SimpleDateFormat("HH:mm:ss", Locale.FRANCE).format(Date(now))
                for (k in changed) {
                    events.addLast("$time $k : ${last[k]!!.raw} -> ${cur[k]!!.raw}" + (if (cur[k]!!.max > 0) " /${cur[k]!!.max}" else ""))
                    while (events.size > 20) events.removeFirst()
                }
                // source retenue : celle déjà connue, sinon un réglage interne plutôt qu'un flux Android
                // (un réglage interne qui bouge remplace un flux Android retenu avant)
                val inner = changed.firstOrNull { !it.startsWith("flux") && volumeName.containsMatchIn(it) }
                val pick = when {
                    source != null && source!!.startsWith("flux") && inner != null -> inner
                    source != null && source in changed -> source
                    source == null || source !in cur -> inner ?: changed.firstOrNull { it.startsWith("flux") }
                    else -> null
                }
                if (pick != null && !source.orEmpty().startsWith("ecran")) {
                    if (pick != source) { source = pick; prefs.edit().putString("source", pick).apply() }
                    val v = scale(cur[pick]!!)
                    if (v != null) {
                        ScreenLink.sendVolume(v, SCALE)
                        status = "$pick = ${cur[pick]!!.raw} → $v/40"
                    }
                }
                if (now - lastDiag > 3000) { lastDiag = now; lastCur = cur; diag(c, cur, initial = false) }
            }
            // on garde les propriétés de la dernière lecture quand elles n'ont pas été relues
            last = if (withProps) cur else cur + last.filterKeys { it.startsWith("prop") && it !in cur }
        }
    }

    private var lastCur: Map<String, Value> = emptyMap()

    /**
     * Fenêtre affichée par l'autoradio (service d'accessibilité) : un nombre ou une barre de réglage.
     * Retenu comme source quand la fenêtre évoque le volume, ou quand c'est la même appli que la dernière fois.
     */
    @Synchronized fun fromScreen(pkg: String, cls: String, numbers: List<Int>, ranges: List<Pair<Float, Float>>, hint: Boolean) {
        val c = appContext ?: return
        if (logActive) return
        val key = "ecran:$pkg"
        val now = System.currentTimeMillis()
        val time = SimpleDateFormat("HH:mm:ss", Locale.FRANCE).format(Date(now))
        val desc = "$time $key/${cls.substringAfterLast('.')}" + (if (hint) " (volume)" else "") +
            " nombres=${numbers.take(6)} barres=${ranges.take(3).map { "${it.first.roundToInt()}/${it.second.roundToInt()}" }}"
        if (events.lastOrNull()?.substringAfter(' ') != desc.substringAfter(' ')) {
            events.addLast(desc)
            while (events.size > 30) events.removeFirst()
        }
        if (hint || source == key || pkg == "com.android.systemui" || pkg.startsWith("com.hzbhd")) {
            val v = ranges.firstOrNull()?.let { (cur, max) -> (cur * SCALE / max).roundToInt() }
                ?: numbers.firstOrNull { it in 0..SCALE }
            if (v != null) {
                if (source != key) { source = key; c.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("source", key).apply() }
                if (v != lastScreen) { lastScreen = v; ScreenLink.sendVolume(v, SCALE); status = "$key → $v/40" }
            }
        }
        if (now - lastDiagAt > 3000) {
            lastDiagAt = now
            kotlinx.coroutines.CoroutineScope(Dispatchers.IO).launch { diag(c, lastCur, initial = false) }
        }
    }

    /** Valeur ramenée sur 0..40. */
    private fun scale(v: Value): Int? = when {
        v.max > 0 -> (v.raw * SCALE / v.max.toFloat()).roundToInt()
        v.raw in 0..SCALE -> v.raw
        v.raw in 0..100 -> (v.raw * SCALE / 100f).roundToInt()
        else -> null
    }.let { it?.coerceIn(0, SCALE) }

    private fun snapshot(c: Context, am: AudioManager?, props: Boolean): Map<String, Value> {
        val out = HashMap<String, Value>()
        if (am != null) for (s in 0..11) runCatching {
            val max = am.getStreamMaxVolume(s)
            if (max > 0) out["flux$s"] = Value(am.getStreamVolume(s), max)
        }
        for ((name, uri) in listOf("system" to Settings.System.CONTENT_URI, "global" to Settings.Global.CONTENT_URI,
                                   "secure" to Settings.Secure.CONTENT_URI)) runCatching {
            c.contentResolver.query(uri, arrayOf("name", "value"), null, null, null)?.use { cur ->
                while (cur.moveToNext()) {
                    val k = cur.getString(0) ?: continue
                    val v = cur.getString(1)?.trim()?.toIntOrNull() ?: continue
                    out["$name:$k"] = Value(v, 0)
                }
            }
        }
        if (props) runCatching {
            val p = Runtime.getRuntime().exec(arrayOf("getprop"))
            p.inputStream.bufferedReader().useLines { lines ->
                for (l in lines) {
                    // [nom]: [valeur]
                    val m = Regex("""^\[([^]]+)]: \[(-?\d+)]$""").find(l.trim()) ?: continue
                    out["prop:" + m.groupValues[1]] = Value(m.groupValues[2].toInt(), 0)
                }
            }
            p.waitFor()
        }
        return out
    }

    /** Ce qu'on voit, envoyé à Home Assistant pour le diagnostic. */
    private suspend fun diag(c: Context, cur: Map<String, Value>, initial: Boolean) {
        if (!Hass.enabled(c)) return
        val attrs = JSONObject()
            .put("friendly_name", "Laguna diagnostic volume")
            .put("icon", "mdi:volume-high")
            .put("changements", JSONArray(events.toList()))
            .put("sources", JSONObject().also { o -> cur.filterKeys { volumeName.containsMatchIn(it) }.toSortedMap().forEach { (k, v) -> o.put(k, if (v.max > 0) "${v.raw}/${v.max}" else "${v.raw}") } })
            .put("debut", initial)
        attrs.put("acces_ecran", if (appContext != null) "service " + (if (screenServiceOn(c)) "actif" else "inactif") else "?")
        val body = JSONObject().put("state", source ?: "aucune").put("attributes", attrs)
        withContext(Dispatchers.IO) { runCatching { Hass.post(c, "sensor.laguna_diag_volume", body) } }
    }

    fun screenServiceOn(c: Context): Boolean =
        (Settings.Secure.getString(c.contentResolver, Settings.Secure.ENABLED_ACCESSIBILITY_SERVICES) ?: "")
            .contains(c.packageName + "/", true)
}
