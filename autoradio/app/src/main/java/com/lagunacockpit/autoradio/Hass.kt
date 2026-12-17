package com.lagunacockpit.autoradio

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.location.Location
import android.location.LocationListener
import android.location.LocationManager
import android.os.Looper
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL

/**
 * Envoi vers Home Assistant par son API REST (POST /api/states/<entité>) avec un jeton longue durée.
 * Entités : sensor.laguna_*, binary_sensor.laguna_*, device_tracker.laguna (position GPS de l'autoradio).
 */
object Hass {
    private const val PREFS = "hass"

    private val _status = MutableStateFlow("")
    val status: StateFlow<String> = _status
    private val _lastSent = MutableStateFlow(0L)
    val lastSent: StateFlow<Long> = _lastSent

    @Volatile var location: Location? = null
        private set
    private val sent = HashMap<String, String>()
    private var lastFull = 0L
    private var lastCan: Boolean? = null

    private fun prefs(c: Context) = c.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
    fun url(c: Context): String = prefs(c).getString("url", BuildConfig.HA_URL)!!
    fun token(c: Context): String = prefs(c).getString("token", BuildConfig.HA_TOKEN)!!
    fun enabled(c: Context) = prefs(c).getBoolean("enabled", BuildConfig.HA_TOKEN.isNotEmpty()) && token(c).isNotEmpty()
    fun configure(c: Context, url: String, token: String, on: Boolean) {
        prefs(c).edit().putString("url", url.trimEnd('/')).putString("token", token.trim()).putBoolean("enabled", on).apply()
        sent.clear()
    }

    private class S(
        val entity: String, val name: String, val icon: String, val unit: String? = null,
        val deviceClass: String? = null, val stateClass: String? = "measurement",
        val value: (Telemetry) -> Any?,
    )

    private fun r(v: Float, digits: Int): Double {
        val m = Math.pow(10.0, digits.toDouble())
        return Math.round(v * m) / m
    }
    private fun onOff(b: Boolean?) = when (b) { true -> "on"; false -> "off"; null -> null }

    private val SENSORS = listOf(
        S("sensor.laguna_carburant", "Laguna carburant", "mdi:gas-station", "L", "volume_storage") { if (it.fuelLevelValid) r(it.fuelLevel, 0) else null },
        S("sensor.laguna_carburant_pourcentage", "Laguna réservoir", "mdi:gauge", "%") { if (it.fuelLevelValid) r(it.fuelLevel * 100 / it.tank, 0) else null },
        S("sensor.laguna_autonomie", "Laguna autonomie", "mdi:map-marker-distance", "km", "distance") { if (it.range > 0) r(it.range, 0) else null },
        S("sensor.laguna_kilometrage", "Laguna kilométrage", "mdi:counter", "km", "distance", "total_increasing") { if (it.odometer > 0) it.odometer else null },
        S("sensor.laguna_consommation_moyenne", "Laguna consommation depuis le plein", "mdi:fuel", "L/100km") { if (it.totalAverage > 0) r(it.totalAverage, 1) else null },
        S("sensor.laguna_distance_depuis_plein", "Laguna distance depuis le plein", "mdi:road-variant", "km", "distance") { r(it.totalKm, 0) },
        S("sensor.laguna_carburant_depuis_plein", "Laguna carburant consommé depuis le plein", "mdi:water", "L", "volume") { r(it.totalLitres, 1) },
        S("sensor.laguna_trajet_distance", "Laguna trajet distance", "mdi:road", "km", "distance") { r(it.tripKm, 1) },
        S("sensor.laguna_trajet_carburant", "Laguna trajet carburant", "mdi:water", "L", "volume") { r(it.tripLitres, 2) },
        S("sensor.laguna_trajet_consommation", "Laguna trajet consommation", "mdi:fuel", "L/100km") { if (it.tripAverage > 0) r(it.tripAverage, 1) else null },
        S("sensor.laguna_trajet_duree", "Laguna trajet durée", "mdi:timer-outline", "min", "duration") { it.tripSeconds / 60 },
        S("sensor.laguna_trajet_vitesse_max", "Laguna trajet vitesse max", "mdi:speedometer", "km/h", "speed") { r(it.tripMaxKmh, 0) },
        S("sensor.laguna_temperature_moteur", "Laguna température moteur", "mdi:coolant-temperature", "°C", "temperature") { if (it.can && it.coolantValid) it.coolant else null },
        S("sensor.laguna_vitesse", "Laguna vitesse", "mdi:speedometer", "km/h", "speed") { if (it.can) it.speed else 0 },
        S("binary_sensor.laguna_contact", "Laguna contact", "mdi:key", null, "power", null) { onOff(it.can) },
        S("binary_sensor.laguna_deverrouillee", "Laguna verrouillage", "mdi:car-key", null, "lock", null) {
            when (it.locked) { 1 -> "off"; 0 -> "on"; else -> null } },
        S("binary_sensor.laguna_portes", "Laguna portes", "mdi:car-door", null, "door", null) {
            onOff(listOf("doorFL", "doorFR", "doorRL", "doorRR").any { k -> it.doors[k] == true }) },
        S("binary_sensor.laguna_coffre", "Laguna coffre", "mdi:car-back", null, "opening", null) { onOff(it.doors["trunk"] == true) },
        S("binary_sensor.laguna_feux", "Laguna feux", "mdi:car-light-dimmed", null, "light", null) {
            onOff(it.lights["pos"] == true || it.lights["low"] == true || it.lights["high"] == true) },
        S("binary_sensor.laguna_frein_a_main", "Laguna frein à main", "mdi:car-brake-parking", null, null, null) { onOff(it.handbrake) },
    )

    /** Appelé toutes les 5 s par le service. */
    fun tick(c: Context) {
        if (!enabled(c)) { _status.value = "Désactivé"; return }
        val t = ScreenLink.telemetry.value ?: return
        val can = t.can && System.currentTimeMillis() - t.receivedAt < 10_000
        val now = System.currentTimeMillis()
        // tout renvoyer de temps en temps (Home Assistant oublie ces états à son redémarrage)
        val full = now - lastFull > 15 * 60_000 || lastCan != can
        try {
            for (s in SENSORS) {
                val v = if (s.entity == "binary_sensor.laguna_contact") onOff(can) else s.value(t)
                val state = v?.toString() ?: "unknown"
                if (!full && sent[s.entity] == state) continue
                val attrs = JSONObject().put("friendly_name", s.name).put("icon", s.icon)
                s.unit?.let { attrs.put("unit_of_measurement", it) }
                s.deviceClass?.let { attrs.put("device_class", it) }
                s.stateClass?.let { attrs.put("state_class", it) }
                post(c, s.entity, JSONObject().put("state", state).put("attributes", attrs))
                sent[s.entity] = state
            }
            location?.let { l ->
                val key = "%.4f,%.4f".format(l.latitude, l.longitude)
                if (full || sent["gps"] != key) {
                    val attrs = JSONObject().put("friendly_name", "Laguna").put("icon", "mdi:car")
                        .put("source_type", "gps").put("latitude", l.latitude).put("longitude", l.longitude)
                        .put("gps_accuracy", l.accuracy.toInt())
                    if (l.hasSpeed()) attrs.put("speed", (l.speed * 3.6).toInt())
                    post(c, "device_tracker.laguna", JSONObject().put("state", "not_home").put("attributes", attrs))
                    sent["gps"] = key
                }
            }
            if (full) lastFull = now
            lastCan = can
            _lastSent.value = now
            _status.value = "Connecté"
        } catch (e: Exception) {
            sent.clear()   // tout renvoyer au retour du réseau
            _status.value = "Hors ligne : ${e.message}"
        }
    }

    @SuppressLint("MissingPermission")
    fun startLocation(c: Context) {
        if (c.checkSelfPermission(android.Manifest.permission.ACCESS_FINE_LOCATION) != PackageManager.PERMISSION_GRANTED) return
        val lm = c.getSystemService(LocationManager::class.java)
        val listener = LocationListener { location = it }
        for (provider in listOf(LocationManager.GPS_PROVIDER, LocationManager.NETWORK_PROVIDER)) {
            if (lm.isProviderEnabled(provider)) {
                lm.requestLocationUpdates(provider, 15_000L, 50f, listener, Looper.getMainLooper())
                lm.getLastKnownLocation(provider)?.let { if (location == null) location = it }
            }
        }
    }

    internal fun post(c: Context, entity: String, body: JSONObject) {
        val conn = URL("${url(c)}/api/states/$entity").openConnection() as HttpURLConnection
        conn.requestMethod = "POST"
        conn.connectTimeout = 8000
        conn.readTimeout = 8000
        conn.doOutput = true
        conn.setRequestProperty("Content-Type", "application/json")
        conn.setRequestProperty("Authorization", "Bearer ${token(c)}")
        conn.outputStream.use { it.write(body.toString().toByteArray(Charsets.UTF_8)) }
        val code = conn.responseCode
        conn.disconnect()
        if (code !in 200..299) throw IllegalStateException("HTTP $code")
    }
}
