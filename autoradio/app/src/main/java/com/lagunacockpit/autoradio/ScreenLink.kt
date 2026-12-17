package com.lagunacockpit.autoradio

import android.app.PendingIntent
import android.content.Context
import android.content.Intent
import android.hardware.usb.UsbManager
import android.os.Build
import android.util.Log
import com.hoho.android.usbserial.driver.CdcAcmSerialDriver
import com.hoho.android.usbserial.driver.Ch34xSerialDriver
import com.hoho.android.usbserial.driver.ProbeTable
import com.hoho.android.usbserial.driver.UsbSerialPort
import com.hoho.android.usbserial.driver.UsbSerialProber
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.util.Calendar
import java.util.concurrent.ConcurrentLinkedQueue

/**
 * Liaison USB avec l'écran ESP32. Le câble transporte l'API de l'écran sous forme de lignes :
 *   envoi   "HTTP GET /api/telemetry"
 *   réponse "[HTTP] GET /api/telemetry -> 200 | 1234 octets | {...}"
 * Rien n'est jamais émis vers la voiture : l'écran reste en écoute seule sur le CAN.
 */
object ScreenLink {
    enum class State { NO_DEVICE, NO_PERMISSION, CONNECTING, CONNECTED, ERROR }

    private const val TAG = "ScreenLink"
    private const val ACTION_PERMISSION = "com.lagunacockpit.autoradio.USB_PERMISSION"
    private const val BAUD = 921600

    private val _state = MutableStateFlow(State.NO_DEVICE)
    val state: StateFlow<State> = _state
    private val _telemetry = MutableStateFlow<Telemetry?>(null)
    val telemetry: StateFlow<Telemetry?> = _telemetry
    private val _settings = MutableStateFlow<JSONObject?>(null)
    val settings: StateFlow<JSONObject?> = _settings
    private val _lastError = MutableStateFlow("")
    val lastError: StateFlow<String> = _lastError

    // débit de carburant des 5 dernières minutes (un point toutes les 3 s), pour la courbe
    private val _flowHistory = MutableStateFlow<List<Float>>(emptyList())
    val flowHistory: StateFlow<List<Float>> = _flowHistory
    private var historyAt = 0L

    private val queue = ConcurrentLinkedQueue<String>()

    // mise à jour du firmware de l'écran par le câble
    @Volatile private var otaFile: java.io.File? = null
    private val _ota = MutableStateFlow("")
    val ota: StateFlow<String> = _ota
    fun updateFirmware(file: java.io.File) { otaFile = file; _ota.value = "en attente de l'écran…" }
    fun rebootScreen() = raw("REBOOT")
    @Volatile private var running = false
    @Volatile private var permissionAsked = 0L

    fun start(context: Context) {
        if (running) return
        running = true
        val app = context.applicationContext
        Thread({ loop(app) }, "ecran-usb").apply { isDaemon = true; start() }
    }

    /** Essais sans écran (émulateur) : adb shell am start -n .../.MainActivity --ez demo true */
    /** Essai du roulage : --ez roule true ; accélère, roule, s'arrête, puis recule. */
    fun demoRolling() {
        demo()
        val closed = _telemetry.value!!.copy(doors = emptyMap(), brake = false)
        Thread {
            val start = System.currentTimeMillis()
            while (true) {
                val s = (System.currentTimeMillis() - start) / 1000f % 40f
                val speed = when { s < 10 -> s * 9; s < 20 -> 90f; s < 24 -> (24 - s) * 22; s < 30 -> 0f; s < 37 -> 6f; else -> 0f }
                _telemetry.value = closed.copy(speed = speed.toInt(), reverse = s >= 29 && s < 38, brake = s in 20f..28f,
                    receivedAt = System.currentTimeMillis())
                Thread.sleep(200)
            }
        }.apply { isDaemon = true }.start()
    }
    fun demo() {
        _state.value = State.CONNECTED
        _telemetry.value = Telemetry(can = true, rpm = 2150, speed = 87, coolant = 89, coolantValid = true, gear = 5,
            odometer = 123456, belt = 1, locked = 0, cruiseState = 2, cruiseSpeed = 90,
            doors = Telemetry.DOOR_NAMES.keys.associateWith { it == "trunk" },
            lights = Telemetry.LIGHT_NAMES.keys.associateWith { it == "pos" || it == "low" },
            fuelLevelValid = true, fuelLevel = 23f, flowValid = true, flowLh = 5.8f, l100 = 6.7f, moving = true,
            range = 251f, tripKm = 42.3f, tripLitres = 3.12f, tripMaxKmh = 128f, tripSeconds = 2460,
            totalKm = 512f, totalLitres = 41.5f, iphoneConnected = true, mediaTitle = "Midnight City",
            mediaArtist = "M83", mediaAlbum = "Hurry Up, We're Dreaming", mediaApp = "Musique", mediaPlaying = true,
            mediaElapsed = 95, mediaDuration = 243, phoneVolume = 60)
        _flowHistory.value = List(100) { i -> 4.5f + 2.5f * kotlin.math.sin(i / 7f).toFloat() + (i % 5) * 0.3f }
        _settings.value = JSONObject("""{"themeIndex":1,"startPage":0,"activePage":1,"brightness":100,
            "brightnessLightsOn":40,"shiftRpm":5000,"redlineRpm":6500,"adviceRpm":2800,"coldRpm":3500,"coldTemp":60,
            "fuelUl":80,"popupDoors":true,"popupLights":true,"popupReverse":true,"popupBelt":true,"popupLock":true,
            "safetyAlerts":true,"tripSummary":true,"rearViewKmh":50}""")
    }

    // ------------------------------------------------------------ commandes
    fun request(method: String, path: String, body: String = "") {
        queue.add(if (body.isEmpty()) "HTTP $method $path" else "HTTP $method $path $body")
    }
    /** Volume : seul le dernier compte (pas de file d'attente quand on tourne vite le bouton). */
    fun sendVolume(v: Int, max: Int) {
        queue.removeIf { it.startsWith("HTTP POST /api/volume") }
        request("POST", "/api/volume", "{\"v\":$v,\"max\":$max}")
    }
    /** Commande brute envoyée à l'écran (diagnostic par adb) ; la réponse part dans le journal, étiquette « Ecran ». */
    fun raw(cmd: String) { queue.add(cmd) }
    fun refreshSettings() = request("GET", "/api/settings")
    fun changeSettings(values: Map<String, Any>) {
        request("POST", "/api/settings", JSONObject(values).toString())
        refreshSettings()
    }
    /** Commande de lecture envoyée à l'iPhone par l'écran (Apple Media Service, en Bluetooth). */
    fun media(cmd: Media) {
        request("POST", "/api/media?cmd=${cmd.id}")
        request("GET", "/api/telemetry")
    }
    enum class Media(val id: Int) { PLAY(0), PAUSE(1), TOGGLE(2), NEXT(3), PREVIOUS(4), VOLUME_UP(5), VOLUME_DOWN(6) }
    fun showPage(page: Int) = request("POST", "/api/page?p=$page")
    fun resetConsumption() = request("POST", "/api/trip/reset")
    fun syncClock() {
        val c = Calendar.getInstance()
        val j = JSONObject()
            .put("h", c.get(Calendar.HOUR_OF_DAY)).put("m", c.get(Calendar.MINUTE)).put("s", c.get(Calendar.SECOND))
            .put("day", c.get(Calendar.DAY_OF_MONTH)).put("month", c.get(Calendar.MONTH) + 1).put("year", c.get(Calendar.YEAR))
        request("POST", "/api/time", j.toString())
    }

    // ------------------------------------------------------------ connexion
    private fun prober(): UsbSerialProber {
        val table = ProbeTable()
        // CH343 (carte Waveshare) : CDC-ACM ; CH340/CH341 d'autres cartes
        table.addProduct(0x1a86, 0x55d3, CdcAcmSerialDriver::class.java)
        table.addProduct(0x1a86, 0x55d4, CdcAcmSerialDriver::class.java)
        table.addProduct(0x1a86, 0x7523, Ch34xSerialDriver::class.java)
        table.addProduct(0x1a86, 0x5523, Ch34xSerialDriver::class.java)
        return UsbSerialProber(table)
    }

    private fun loop(context: Context) {
        if (_telemetry.value != null && _settings.value?.has("rearViewKmh") == true && _state.value == State.CONNECTED) return
        val usb = context.getSystemService(Context.USB_SERVICE) as UsbManager
        while (running) {
            try {
                val driver = prober().findAllDrivers(usb).firstOrNull()
                    ?: UsbSerialProber.getDefaultProber().findAllDrivers(usb).firstOrNull { it.device.vendorId == 0x1a86 }
                if (driver == null) {
                    _state.value = State.NO_DEVICE
                    Thread.sleep(1500)
                    continue
                }
                if (!usb.hasPermission(driver.device)) {
                    _state.value = State.NO_PERMISSION
                    if (System.currentTimeMillis() - permissionAsked > 15000) {
                        permissionAsked = System.currentTimeMillis()
                        val flags = if (Build.VERSION.SDK_INT >= 31) PendingIntent.FLAG_MUTABLE else 0
                        val pi = PendingIntent.getBroadcast(context, 0,
                            Intent(ACTION_PERMISSION).setPackage(context.packageName), flags)
                        usb.requestPermission(driver.device, pi)
                    }
                    Thread.sleep(1000)
                    continue
                }
                _state.value = State.CONNECTING
                val conn = usb.openDevice(driver.device) ?: throw IllegalStateException("ouverture USB refusée")
                val port = driver.ports[0]
                port.open(conn)
                try {
                    port.setParameters(BAUD, 8, UsbSerialPort.STOPBITS_1, UsbSerialPort.PARITY_NONE)
                    // DTR/RTS pilotent le reset de l'ESP32 : on les laisse au repos
                    try { port.dtr = false; port.rts = false } catch (_: Exception) {}
                    session(port)
                } finally {
                    try { port.close() } catch (_: Exception) {}
                }
            } catch (e: Exception) {
                Log.w(TAG, "liaison", e)
                _lastError.value = e.message ?: e.javaClass.simpleName
                _state.value = State.ERROR
                Thread.sleep(2000)
            }
        }
    }

    private fun session(port: UsbSerialPort) {
        val buf = ByteArray(16384)
        val line = StringBuilder()
        var lastPoll = 0L
        var waitingSince = 0L
        var lastData = System.currentTimeMillis()
        var lastClock = 0L
        queue.clear()
        refreshSettings()
        while (running) {
            otaFile?.let { otaFile = null; flash(port, it); return }
            val now = System.currentTimeMillis()
            if (now - lastClock > 10 * 60_000) { syncClock(); lastClock = now }
            // une requête à la fois : la carte répond dans l'ordre
            if (waitingSince == 0L || now - waitingSince > 1500) {
                val cmd = queue.poll() ?: if (now - lastPoll >= 200) {
                    lastPoll = now; "HTTP GET /api/telemetry"
                } else null
                if (cmd != null) {
                    port.write((cmd + "\n").toByteArray(Charsets.UTF_8), 500)
                    waitingSince = now
                }
            }
            val n = port.read(buf, 50)
            if (n > 0) {
                lastData = now
                for (i in 0 until n) {
                    val c = buf[i].toInt() and 0xFF
                    if (c == '\n'.code) {
                        if (handleLine(line.toString().trimEnd('\r'))) waitingSince = 0L
                        line.setLength(0)
                    } else if (line.length < 65536) line.append(c.toChar())
                }
            } else if (now - lastData > 5000) {
                throw IllegalStateException("l'écran ne répond plus")
            }
        }
    }

    /**
     * Envoie le firmware : OTA <taille> <md5>, puis des blocs de 3 Ko en base64, chacun confirmé par l'écran.
     * L'écran vérifie le md5, change d'emplacement et redémarre ; l'ancien firmware reste en place si ça échoue.
     */
    private fun flash(port: UsbSerialPort, file: java.io.File) {
        val data = file.readBytes()
        val md5 = java.security.MessageDigest.getInstance("MD5").digest(data).joinToString("") { "%02x".format(it) }
        val buf = ByteArray(4096)
        val line = StringBuilder()
        fun send(s: String) = port.write((s + "\n").toByteArray(Charsets.US_ASCII), 2000)
        fun waitFor(prefix: String, ms: Long): String {
            val end = System.currentTimeMillis() + ms
            while (System.currentTimeMillis() < end) {
                val n = port.read(buf, 100)
                for (i in 0 until n) {
                    val c = buf[i].toInt() and 0xFF
                    if (c == '\n'.code) {
                        val l = String(line.map { it.code.toByte() }.toByteArray(), Charsets.UTF_8).trimEnd('\r')
                        line.setLength(0)
                        if (l.startsWith("[OTA] erreur")) throw IllegalStateException(l)
                        if (l.startsWith(prefix)) return l
                    } else if (line.length < 8192) line.append(c.toChar())
                }
            }
            throw IllegalStateException("pas de réponse ($prefix)")
        }
        try {
            Log.i(TAG, "mise à jour : ${data.size} octets, md5 $md5")
            _ota.value = "préparation…"
            send("OTA ${data.size} $md5")
            waitFor("[OTA] prêt", 15000)          // effacement de l'emplacement libre
            // OTAD <position> <crc32> <base64> : l'écran répond toujours la position qu'il attend,
            // un bloc abîmé ou perdu est simplement renvoyé depuis cette position
            var at = 0
            var stuck = 0
            var lastPct = -1L
            val started = System.currentTimeMillis()
            val crc = java.util.zip.CRC32()
            while (at < data.size) {
                val n = minOf(3072, data.size - at)
                crc.reset(); crc.update(data, at, n)
                send("OTAD $at ${java.lang.Long.toHexString(crc.value)} " +
                    android.util.Base64.encodeToString(data, at, n, android.util.Base64.NO_WRAP))
                val got = try {
                    waitFor("[OTA] ok ", 5000).removePrefix("[OTA] ok ").trim().toInt()
                } catch (e: IllegalStateException) {
                    if (e.message?.startsWith("[OTA]") == true) throw e
                    send("")                      // pas de réponse : on vide la ligne et on renvoie
                    at
                }
                if (got > at) stuck = 0 else if (++stuck > 25) throw IllegalStateException("trop d'erreurs de transmission à $at")
                if (got !in 0..data.size) throw IllegalStateException("position $got incohérente")
                at = got
                val pct = at * 100L / data.size
                if (pct != lastPct) {
                    lastPct = pct
                    _ota.value = "envoi $pct % (${(System.currentTimeMillis() - started) / 1000} s)"
                }
            }
            _ota.value = "vérification…"
            send("OTAEND")
            waitFor("[OTA] fini", 20000)
            _ota.value = "terminé : l'écran redémarre sur le nouveau firmware"
        } catch (e: Exception) {
            _ota.value = "échec : ${e.message} (l'écran garde son firmware actuel)"
            Log.w(TAG, "mise à jour", e)
        }
    }

    /** Renvoie vrai si la ligne est une réponse de l'API. */
    private fun handleLine(raw: String): Boolean {
        // octets UTF-8 lus un par un : on les recompose
        val text = String(raw.map { it.code.toByte() }.toByteArray(), Charsets.UTF_8)
        if (!text.startsWith("[HTTP] ")) { if (text.isNotBlank()) android.util.Log.i("Ecran", text); return false }
        val arrow = text.indexOf(" -> ")
        if (arrow < 0) return true
        val head = text.substring(7, arrow).split(' ')
        val path = head.getOrNull(1) ?: return true
        val parts = text.substring(arrow + 4).split(" | ", limit = 3)
        val code = parts.getOrNull(0)?.trim()?.toIntOrNull() ?: 0
        val body = parts.getOrNull(2) ?: ""
        _state.value = State.CONNECTED
        if (code != 200) return true
        when {
            path == "/api/telemetry" -> Telemetry.parse(body)?.let {
                _telemetry.value = it
                val now = System.currentTimeMillis()
                if (it.flowValid && now - historyAt >= 3000) {
                    historyAt = now
                    _flowHistory.value = (_flowHistory.value + it.flowLh).takeLast(100)
                }
            }
            path == "/api/settings" && head[0] == "GET" -> try { _settings.value = JSONObject(body) } catch (_: Exception) {}
        }
        return true
    }
}
