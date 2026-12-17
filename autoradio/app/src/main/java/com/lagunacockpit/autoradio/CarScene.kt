package com.lagunacockpit.autoradio

import android.view.Surface

/** Le moteur de rendu de l'écran ESP32 (car3d.cpp), compilé pour l'autoradio. */
object CarNative {
    init { System.loadLibrary("laguna3d") }

    /** open : AVG, AVD, ARG, ARD, capot, hayon (0..1). Couleurs en 0xRRGGBB. */
    @JvmStatic external fun render(surface: Surface, open: FloatArray, flags: Int, yaw: Float, pitch: Float, dist: Float,
                                   accent: Int, top: Int, bottom: Int,
                                   wheelAngle: Float, roadPos: Float, road: Float): Boolean
}

/** Position de la caméra, comme Camera de l'écran : yaw 0 = derrière, 180 = devant ; pitch en degrés. */
data class Cam(val yaw: Float, val pitch: Float, val dist: Float)

/**
 * La scène, avec les mêmes règles que l'écran (src/core/ui.cpp et anim.h) :
 * vue choisie selon les ouvrants et la marche arrière, ouvrants animés en 0,7 s avec la caméra,
 * balayage devant les phares à l'allumage, clignotants, plateau retiré en roulant.
 * Quand la voiture avance, les roues tournent et la route défile selon la vitesse (en sens inverse en marche arrière).
 * En plus : on peut tourner autour au doigt (et zoomer) ; la voiture reste où on la laisse.
 * Les ouvrants, phares et clignotants continuent de s'animer ; « Vue auto » remet la caméra de l'écran.
 */
object CarScene {
    // vues de l'écran (SPRITE_CAMS)
    private val FRONT = Cam(215f, 18f, 10.6f)
    private val REVERSE = Cam(0f, 33f, 13.0f)
    private val DOORS = listOf(Cam(248f, 30f, 10.6f), Cam(112f, 30f, 10.6f), Cam(292f, 30f, 10.6f), Cam(68f, 30f, 10.6f))
    private val TRUNK = Cam(332f, 30f, 10.6f)
    private val KEYS = listOf("doorFL", "doorFR", "doorRL", "doorRR", "hood", "trunk")
    private const val OPEN_MS = 700f

    private var t: Telemetry? = null
    private val target = FloatArray(6)
    private val progress = FloatArray(6)
    private var lastStep = 0L

    // caméra automatique : fondu de from vers to
    private var from = FRONT
    private var to = FRONT
    private var blendAt = 0L
    private var blendMs = OPEN_MS

    // balayage des phares
    private var lightsWere = false
    private var sweepAt = 0L

    // conduite (plateau retiré au-delà de 3 km/h, remis après 4 s d'arrêt)
    private var driving = false
    private var movedAt = 0L

    // roulage : vitesse affichée lissée (signée, négative en marche arrière), roues et route
    private var rollSpeed = 0f
    private var wheelAngle = 0f
    private var roadPos = 0f
    private var road = 0f
    private const val ROAD_PERIOD = 2.4f
    private const val TURN = 6.2831853f

    // rotation au doigt
    private var manual: Cam? = null
    private var touchedAt = 0L
    private var shown = FRONT

    @Synchronized fun update(nt: Telemetry?) {
        val now = System.currentTimeMillis()
        val opened = KEYS.withIndex().filter { (i, k) -> (nt?.doors?.get(k) == true) && target[i] < 0.5f }
        for ((i, k) in KEYS.withIndex()) target[i] = if (nt?.doors?.get(k) == true) 1f else 0f
        val lights = nt?.lights?.let { it["low"] == true || it["high"] == true } ?: false
        if (lights && !lightsWere && !driving && target.all { it == 0f } && manual == null && nt?.reverse != true)
            sweepAt = now
        if (!lights) sweepAt = 0L
        lightsWere = lights
        val canDrive = nt != null && nt.can && !nt.anyDoorOpen
        if (canDrive && nt!!.speed >= 3) { driving = true; movedAt = now }
        else if (!canDrive || now - movedAt > 4000) driving = false
        if (driving) sweepAt = 0L
        t = nt
        retarget(now)
    }

    private fun autoCam(): Cam {
        val o = target
        val count = o.count { it > 0f }
        val first = o.indexOfFirst { it > 0f }
        if (count == 0) return if (t?.reverse == true) REVERSE else FRONT
        if (count == 1 && first == 5) return TRUNK
        if (count == 1 && first <= 3) return DOORS[first]
        val left = o[0] > 0 || o[2] > 0
        val right = o[1] > 0 || o[3] > 0
        return when {
            count == 1 -> Cam(205f, 34f, 10.6f)
            left && !right -> Cam(270f, 45f, 11.8f)
            right && !left -> Cam(90f, 45f, 11.8f)
            else -> Cam(0f, 66f, 15.0f)
        }
    }

    private fun retarget(now: Long) {
        val next = autoCam()
        if (next == to) return
        blendMs = if (next == REVERSE || to == REVERSE) 900f else OPEN_MS
        from = shown
        to = next
        blendAt = now
    }

    @Synchronized fun drag(dx: Float, dy: Float, zoom: Float) {
        val c = manual ?: shown
        manual = Cam((c.yaw - dx * 0.35f + 360f) % 360f, (c.pitch + dy * 0.2f).coerceIn(4f, 80f),
            (c.dist / zoom).coerceIn(7f, 18f))
        touchedAt = System.currentTimeMillis()
        sweepAt = 0L
        _manualOn.value = true
    }

    private fun ease(x: Float) = if (x <= 0f) 0f else if (x >= 1f) 1f else x * x * (3 - 2 * x)
    private fun blend(a: Cam, b: Cam, k: Float): Cam {
        val d = ((b.yaw - a.yaw + 540f) % 360f) - 180f
        return Cam(a.yaw + d * k, a.pitch + (b.pitch - a.pitch) * k, a.dist + (b.dist - a.dist) * k)
    }

    /** Caméra du balayage des phares (animCamera(AN_LIGHTS) de l'écran). */
    private fun sweep(x: Float): Cam {
        val low = Cam(162f, 11f, 9.4f)
        val end = Cam(206f, 11f, 9.4f)
        return when {
            x < 0.25f -> blend(FRONT, low, ease(x / 0.25f))
            x < 0.80f -> blend(low, end, ease((x - 0.25f) / 0.55f))
            else -> blend(end, FRONT, ease((x - 0.80f) / 0.20f))
        }
    }

    class Frame(val open: FloatArray, val flags: Int, val cam: Cam, val wheel: Float, val roadPos: Float, val road: Float) {
        fun same(o: Frame?) = o != null && o.flags == flags && o.cam == cam &&
            o.wheel == wheel && o.roadPos == roadPos && o.road == road && o.open.contentEquals(open)
    }

    /**
     * Fait avancer les roues et la route. Mêmes vitesses apparentes que l'écran (Ui::drawRoad), volontairement
     * bornées : à la vraie vitesse, les branches et les tirets sembleraient tourner ou défiler à l'envers.
     */
    private fun roll(now: Long, sec: Float): Boolean {
        val v = t
        // liaison avec l'écran perdue : on ne continue pas à rouler sur une vieille vitesse
        val live = v != null && v.can && now - v.receivedAt < 3000
        val wanted = if (live && v!!.speed >= 1) v.speed * (if (v.reverse) -1f else 1f) else 0f
        // la vitesse arrive 5 fois par seconde, au km/h près : on lisse
        rollSpeed += (wanted - rollSpeed) * (1 - kotlin.math.exp(-sec / 0.35f))
        if (wanted == 0f && kotlin.math.abs(rollSpeed) < 0.5f) rollSpeed = 0f
        val shownRoad = if (driving && live) 1f else 0f
        road = if (shownRoad > road) minOf(shownRoad, road + sec / 0.6f) else maxOf(shownRoad, road - sec / 0.6f)
        if (rollSpeed == 0f) return road != shownRoad
        val a = kotlin.math.abs(rollSpeed)
        val dir = if (rollSpeed < 0) -1f else 1f
        val start = minOf(1f, a / 3f)            // démarrage et arrêt en douceur
        val rev = minOf(1.6f, 0.35f + a * 0.012f) * start * dir
        val ground = minOf(8f, 0.9f + a * 0.055f) * start * dir
        wheelAngle = (wheelAngle - rev * TURN * sec) % TURN      // le haut de la roue part vers l'avant
        roadPos = (roadPos + ground * sec).mod(ROAD_PERIOD)
        return true
    }

    /** Image à afficher maintenant (et si une animation est en cours). */
    @Synchronized fun frame(now: Long): Pair<Frame, Boolean> {
        val ms = if (lastStep == 0L) 0L else (now - lastStep).coerceIn(0, 100)
        val dt = ms / OPEN_MS
        lastStep = now
        var moving = roll(now, ms / 1000f)
        for (i in 0 until 6) {
            val p = progress[i]
            progress[i] = if (target[i] > p) minOf(target[i], p + dt) else maxOf(target[i], p - dt)
            if (progress[i] != target[i]) moving = true
        }
        val open = FloatArray(6) { ease(progress[it]) }

        // caméra : doigt, sinon balayage des phares, sinon vue automatique
        val m = manual
        var cam: Cam
        if (m != null) cam = m
        else {
            val k = (now - blendAt) / blendMs
            cam = if (k >= 1f) to else blend(from, to, ease(k))
            if (k < 1f) moving = true
            if (sweepAt != 0L) {
                val x = (now - sweepAt) / 3600f
                if (x < 1f && to == FRONT) { cam = sweep(x); moving = true } else sweepAt = 0L
            }
        }
        shown = cam

        val v = t
        val l = v?.lights ?: emptyMap()
        val blinkOn = (now / 400) % 2 == 0L
        val turnL = l["turnL"] == true
        val turnR = l["turnR"] == true
        if (turnL || turnR) moving = true
        var flags = 0
        if (l["pos"] == true) flags = flags or 1
        if (l["low"] == true || sweepAt != 0L) flags = flags or 2
        if (l["high"] == true) flags = flags or 4
        if (l["fogFront"] == true) flags = flags or 8
        if (l["fogRear"] == true) flags = flags or 16
        if (v?.brake == true) flags = flags or 32
        if (v?.reverse == true) flags = flags or 64
        if (turnL && blinkOn) flags = flags or 128
        if (turnR && blinkOn) flags = flags or 256
        if (!driving) flags = flags or 512
        return Frame(open, flags, cam, wheelAngle, roadPos, road) to moving
    }

    private val _manualOn = kotlinx.coroutines.flow.MutableStateFlow(false)
    val manualOn: kotlinx.coroutines.flow.StateFlow<Boolean> = _manualOn

    /** Retour à la vue automatique de l'écran, en douceur. */
    @Synchronized fun autoView() {
        val m = manual ?: return
        manual = null
        from = m; blendAt = System.currentTimeMillis(); blendMs = 900f
        _manualOn.value = false
    }
}
