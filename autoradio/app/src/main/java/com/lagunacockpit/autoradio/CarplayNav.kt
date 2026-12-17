package com.lagunacockpit.autoradio

import android.util.Log
import android.view.Surface
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * Écran secondaire CarPlay (« instrument cluster ») : l'iPhone y envoie la carte d'instruction de navigation
 * (Plans, Waze, Google Maps) ou un plan. Bibliothèque système d'AutoChips, appelée par réflexion :
 * CarplayManager.getDefaultManager().showUI(écran, surface, adresse). Il faut alt="1" dans carplayaccessoryinfo.xml.
 */
object CarplayNav {
    private const val TAG = "NavCarPlay"
    const val CARD = "maps:/car/instrumentcluster/instructioncard"
    const val MAP = "maps:/car/instrumentcluster/map"
    const val ALT_SCREEN = 1

    private val _status = MutableStateFlow("")
    val status: StateFlow<String> = _status

    private val manager: Any? by lazy {
        try {
            Class.forName("com.autochips.carplay.CarplayManager").getMethod("getDefaultManager").invoke(null)
        } catch (e: Throwable) { Log.w(TAG, "CarplayManager absent", e); null }
    }

    fun connected(): Boolean = try {
        (manager?.javaClass?.getMethod("getConnectedDevices")?.invoke(manager) as? List<*>)?.isNotEmpty() == true
    } catch (e: Throwable) { false }

    fun navigating(): Boolean = try {
        val st = manager!!.javaClass.getMethod("getAppState").invoke(manager)
        st!!.javaClass.getMethod("isNavigating").invoke(st) as Boolean
    } catch (e: Throwable) { false }

    fun show(surface: Surface, url: String): Int = try {
        val m = manager ?: return -100
        lastSurface = surface
        val r = m.javaClass.getMethod("showUI", Int::class.javaPrimitiveType, Surface::class.java, String::class.java)
            .invoke(m, ALT_SCREEN, surface, url) as Int
        Log.i(TAG, "showUI($ALT_SCREEN, $url) = $r")
        _status.value = if (r == 0) "" else "CarPlay refuse l'écran secondaire (code $r)"
        r
    } catch (e: Throwable) {
        val c = (e as? java.lang.reflect.InvocationTargetException)?.targetException ?: e
        Log.w(TAG, "showUI", c)
        _status.value = "Erreur : ${c.javaClass.simpleName} ${c.message ?: ""}"
        -1
    }

    /** Diagnostic (adb) : appelle une méthode de CarplayManager avec des entiers, booléens ou textes. */
    fun call(name: String, args: List<String>): String = try {
        val m = manager!!
        val meth = m.javaClass.methods.first { it.name == name && it.parameterTypes.size == args.size &&
            it.parameterTypes.none { p -> p == Surface::class.java } }
        val vals = meth.parameterTypes.mapIndexed { i, t -> when (t) {
            Int::class.javaPrimitiveType -> args[i].toInt(); Boolean::class.javaPrimitiveType -> args[i].toBoolean()
            else -> args[i] } }.toTypedArray()
        val r = meth.invoke(m, *vals)
        Log.i(TAG, "$name$args = $r"); "$r"
    } catch (e: Throwable) { Log.w(TAG, "appel $name", e); "erreur" }

    @Volatile var lastSurface: Surface? = null

    // ---- écran principal de CarPlay dans une vue de l'appli (comme le fait l'appli CarPlay d'origine)
    @Volatile var MAIN_W = 1024
    @Volatile var MAIN_H = 600
    /** CarPlay sur tout l'écran (barre et panneau cachés). */
    val fullscreen = androidx.compose.runtime.mutableStateOf(false)
    /** Dernier appui à 3 doigts : fait apparaître le bouton « Réduire » du plein écran. */
    val showExit = androidx.compose.runtime.mutableStateOf(0L)

    /** Taille en pixels de la case où CarPlay est affiché (mise à jour par l'écran). */
    @Volatile var boxPx: Pair<Int, Int> = 0 to 0

    /** Résolution actuelle de CarPlay, lue dans sa configuration. */
    fun readFormat() {
        try {
            val x = java.io.File("/data/system/carplay/carplayaccessoryinfo.xml").readText()
            val w = Regex(""" width="(\d+)"""").find(x)?.groupValues?.get(1)?.toInt()
            val h = Regex(""" height="(\d+)"""").find(x)?.groupValues?.get(1)?.toInt()
            if (w != null && h != null && w > 0 && h > 0) { MAIN_W = w; MAIN_H = h }
        } catch (e: Exception) { Log.w(TAG, "lecture du format", e) }
    }

    @Volatile var appContext: android.content.Context? = null
    private fun prefs() = appContext?.getSharedPreferences("carplay", 0)

    /** Au démarrage, le système remet 1024 x 600 : on réapplique la résolution choisie (vérifié par le service). */
    fun keepFormat() {
        val p = prefs() ?: return
        val w = p.getInt("w", 0); val h = p.getInt("h", 0)
        if (w == 0 || !connected()) return
        readFormat()
        if (MAIN_W != w || MAIN_H != h) { Log.i(TAG, "résolution remise : ${w}x$h"); setResolution(w, h) }
    }

    /** Résolution qui remplit la case sans bandes (au moins 800 x 480, multiple de 8), puis reconnexion. */
    fun fitToBox() {
        Thread {
            Thread.sleep(800)              // la case a pris sa nouvelle taille
            val (bw, bh) = boxPx
            if (bw <= 0 || bh <= 0) return@Thread
            val k = maxOf(1f, 800f / bw, 480f / bh)
            val w = Math.round(bw * k / 8) * 8
            val h = Math.round(bh * k / 8) * 8
            if (w != MAIN_W || h != MAIN_H) setResolution(w, h)
        }.start()
    }

    /** Change la résolution demandée à l'iPhone, puis le reconnecte pour qu'il la prenne. */
    fun setResolution(w: Int, h: Int) {
        prefs()?.edit()?.putInt("w", w)?.putInt("h", h)?.apply()
        try {
            val m = manager ?: return
            val i = Int::class.javaPrimitiveType
            m.javaClass.getMethod("setVideoResolution", i, i).invoke(m, w, h)
            // taille physique : 0,158 mm par pixel comme l'écran de l'autoradio (162 mm pour 1024)
            m.javaClass.getMethod("setScreenSize", i, i).invoke(m, w * 162 / 1024, h * 162 / 1024)
            MAIN_W = w; MAIN_H = h
            Log.i(TAG, "résolution ${w}x$h")
            reconnect()
        } catch (e: Throwable) { Log.w(TAG, "résolution", e); _status.value = "Changement de résolution refusé" }
    }

    /** L'appli CarPlay d'origine est-elle au premier plan ? (statistiques d'usage, autorisées par le service) */
    private var lastFg: String? = null
    fun nativeInFront(c: android.content.Context): Boolean {
        val um = c.getSystemService(android.content.Context.USAGE_STATS_SERVICE) as android.app.usage.UsageStatsManager
        val now = System.currentTimeMillis()
        val ev = um.queryEvents(now - 10_000, now)
        val e = android.app.usage.UsageEvents.Event()
        while (ev.hasNextEvent()) {
            ev.getNextEvent(e)
            if (e.eventType == android.app.usage.UsageEvents.Event.MOVE_TO_FOREGROUND) lastFg = e.packageName + "/" + e.className
        }
        return lastFg?.startsWith("com.autochips.carplayapp/") == true
    }

    /** Remplace l'appli CarPlay d'origine par l'onglet CarPlay de la Laguna, en plein écran. */
    fun takeOver(c: android.content.Context) {
        Log.i(TAG, "appli CarPlay d'origine au premier plan : on la remplace")
        lastFg = null
        // ouverte par notre propre reconnexion (changement de résolution) : on garde le mode actuel
        if (android.os.SystemClock.elapsedRealtime() - reconnectAt > 20_000) fullscreen.value = true
        c.startActivity(android.content.Intent(c, MainActivity::class.java).putExtra("tab", "CARPLAY").putExtra("plein", fullscreen.value)
            .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT))
    }

    @Volatile private var reconnectAt = 0L
    fun reconnect() {
        reconnectAt = android.os.SystemClock.elapsedRealtime()
        Thread {
            try {
                val m = manager ?: return@Thread
                val devs = (m.javaClass.getMethod("getConnectedDevices").invoke(m) as? List<*>).orEmpty().filterNotNull()
                val cls = Class.forName("com.autochips.carplay.CarplayDevice")
                for (d in devs) Log.i(TAG, "déconnexion = " + m.javaClass.getMethod("disconnect", cls).invoke(m, d))
                Thread.sleep(3000)
                for (d in devs) Log.i(TAG, "connexion = " + m.javaClass.getMethod("connect", cls).invoke(m, d))
                // l'appli CarPlay d'origine s'ouvre à la connexion : on revient sur l'onglet CarPlay de la Laguna
                appContext?.let { c ->
                    for (k in 0 until 3) {
                        Thread.sleep(2500)
                        c.startActivity(android.content.Intent(c, MainActivity::class.java).putExtra("tab", "CARPLAY").putExtra("plein", fullscreen.value)
                            .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT))
                    }
                }
            } catch (e: Throwable) {
                val c = (e as? java.lang.reflect.InvocationTargetException)?.targetException ?: e
                Log.w(TAG, "reconnexion", c); _status.value = "Reconnexion refusée : ${c.message ?: c.javaClass.simpleName}"
            }
        }.start()
    }

    fun startMain(surface: Surface): Int = try {
        val m = manager ?: return -100
        val r = m.javaClass.getMethod("startVideo", Surface::class.java).invoke(m, surface) as Int
        // l'iPhone n'envoie l'image que si l'interface CarPlay lui est demandée
        val u = m.javaClass.getMethod("requestDeviceUI", Int::class.javaPrimitiveType, String::class.java).invoke(m, 1, null)
        Log.i(TAG, "startVideo = $r, requestDeviceUI = $u")
        _status.value = if (r == 0) "" else "CarPlay refuse l'affichage (code $r)"
        r
    } catch (e: Throwable) {
        val c = (e as? java.lang.reflect.InvocationTargetException)?.targetException ?: e
        Log.w(TAG, "startVideo", c); _status.value = "Erreur : ${c.javaClass.simpleName}"; -1
    }

    fun stopMain() {
        try { manager?.let { it.javaClass.getMethod("stopVideo", Boolean::class.javaPrimitiveType).invoke(it, false) } }
        catch (e: Throwable) { Log.w(TAG, "stopVideo", e) }
    }

    /** Toucher, en pixels de l'image CarPlay (1024 x 600). */
    fun touch(down: Boolean, x: Int, y: Int) {
        try {
            manager?.let { it.javaClass.getMethod("updateTouchScreen", Boolean::class.javaPrimitiveType,
                Int::class.javaPrimitiveType, Int::class.javaPrimitiveType).invoke(it, down, x, y) }
        } catch (e: Throwable) { Log.w(TAG, "toucher", e) }
    }

    // Ne jamais appeler stopUI : l'iPhone n'envoie plus l'écran secondaire ensuite (jusqu'à la reconnexion).
    // Quand rien n'est affiché, le flux continue vers une surface invisible.
    private val parking: Surface by lazy {
        Surface(android.graphics.SurfaceTexture(0).apply { setDefaultBufferSize(640, 320) })
    }
    fun park(url: String) { show(parking, url) }
}
