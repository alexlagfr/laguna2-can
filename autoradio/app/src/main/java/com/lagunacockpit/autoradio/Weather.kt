package com.lagunacockpit.autoradio

import android.annotation.SuppressLint
import android.content.Context
import android.content.pm.PackageManager
import android.location.Location
import android.location.LocationManager
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow
import org.json.JSONObject
import java.net.HttpURLConnection
import java.net.URL
import java.util.Locale

/** Météo du lieu où se trouve la voiture (Open-Meteo, gratuit et sans compte). */
object Weather {
    data class Now(
        val temperature: Float,
        val code: Int,
        val wind: Float,
        val min: Float,
        val max: Float,
        val rainChance: Int,
        val at: Long = System.currentTimeMillis(),
    ) {
        val label: String get() = describe(code)
    }

    private val _current = MutableStateFlow<Now?>(null)
    val current: StateFlow<Now?> = _current
    private val _status = MutableStateFlow("En attente de la position")
    val status: StateFlow<String> = _status

    @SuppressLint("MissingPermission")
    private fun location(context: Context): Location? {
        val granted = context.checkSelfPermission(android.Manifest.permission.ACCESS_COARSE_LOCATION) ==
            PackageManager.PERMISSION_GRANTED
        if (!granted) return null
        val lm = context.getSystemService(LocationManager::class.java)
        // la plus récente : suivi GPS en continu (Hass) ou dernière position connue du système
        return (lm.getProviders(true).mapNotNull { lm.getLastKnownLocation(it) } + listOfNotNull(Hass.location))
            .maxByOrNull { it.time }
    }

    private var lastPlace: Location? = null

    /** Faut-il recharger : rien encore, plus de 15 min, ou la voiture a fait plus de 3 km. */
    fun stale(context: Context): Boolean {
        val now = _current.value ?: return true
        if (System.currentTimeMillis() - now.at > 15 * 60_000) return true
        val here = location(context) ?: return false
        return lastPlace?.let { here.distanceTo(it) > 3000 } ?: true
    }

    /** Température actuelle envoyée à l'écran du tableau de bord (en haut à gauche de l'accueil). */
    fun sendToScreen() {
        val n = _current.value ?: return
        if (System.currentTimeMillis() - n.at > 2 * 3600_000L) return
        ScreenLink.request("POST", "/api/weather", "{\"t\":${String.format(Locale.US, "%.1f", n.temperature)},\"code\":${n.code}}")
    }

    fun refresh(context: Context) {
        val loc = location(context) ?: run { _status.value = "Position inconnue"; return }
        lastPlace = loc
        try {
            // position arrondie à ~1 km : suffisant pour la météo
            val lat = String.format(Locale.US, "%.2f", loc.latitude)
            val lon = String.format(Locale.US, "%.2f", loc.longitude)
            val url = URL("https://api.open-meteo.com/v1/forecast?latitude=$lat&longitude=$lon" +
                "&current=temperature_2m,weather_code,wind_speed_10m" +
                "&daily=temperature_2m_max,temperature_2m_min,precipitation_probability_max&forecast_days=1&timezone=auto")
            val c = url.openConnection() as HttpURLConnection
            c.connectTimeout = 8000
            c.readTimeout = 8000
            val text = c.inputStream.bufferedReader().use { it.readText() }
            val j = JSONObject(text)
            val cur = j.getJSONObject("current")
            val d = j.getJSONObject("daily")
            _current.value = Now(
                temperature = cur.getDouble("temperature_2m").toFloat(),
                code = cur.getInt("weather_code"),
                wind = cur.getDouble("wind_speed_10m").toFloat(),
                min = d.getJSONArray("temperature_2m_min").getDouble(0).toFloat(),
                max = d.getJSONArray("temperature_2m_max").getDouble(0).toFloat(),
                rainChance = d.getJSONArray("precipitation_probability_max").optInt(0),
            )
            _status.value = ""
        } catch (e: Exception) {
            _status.value = "Pas d'internet"
        }
    }

    fun describe(code: Int): String = when (code) {
        0 -> "Ciel dégagé"
        1, 2 -> "Éclaircies"
        3 -> "Couvert"
        45, 48 -> "Brouillard"
        51, 53, 55, 56, 57 -> "Bruine"
        61, 63, 65, 66, 67 -> "Pluie"
        71, 73, 75, 77 -> "Neige"
        80, 81, 82 -> "Averses"
        85, 86 -> "Averses de neige"
        95, 96, 99 -> "Orage"
        else -> "—"
    }
}
