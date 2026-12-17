package com.lagunacockpit.autoradio

import org.json.JSONObject

/** Données envoyées par l'écran ESP32 (route /api/telemetry). */
data class Telemetry(
    val can: Boolean = false,
    val rpm: Int = 0,
    val speed: Int = 0,
    val coolant: Int = 0,
    val coolantValid: Boolean = false,
    val throttle: Int = 0,
    val steering: Float = 0f,
    val gear: Int = 0,
    val odometer: Long = 0,
    val belt: Int = -1,           // 1 bouclée, 0 débouclée, -1 inconnu
    val locked: Int = -1,         // 1 verrouillé, 0 déverrouillé, -1 inconnu
    val cruiseState: Int = 0,
    val cruiseSpeed: Int = 0,
    val page: Int = 0,
    val doors: Map<String, Boolean> = emptyMap(),
    val lights: Map<String, Boolean> = emptyMap(),
    val handbrake: Boolean = false,
    val brake: Boolean = false,
    val reverse: Boolean = false,
    val neutral: Boolean = false,
    val fuelLevelValid: Boolean = false,
    val fuelLevel: Float = 0f,
    val tank: Int = 68,
    val flowValid: Boolean = false,
    val flowLh: Float = 0f,
    val l100: Float = 0f,
    val moving: Boolean = false,
    val range: Float = 0f,
    val tripKm: Float = 0f,
    val tripLitres: Float = 0f,
    val tripMaxKmh: Float = 0f,
    val tripSeconds: Long = 0,
    val totalKm: Float = 0f,
    val totalLitres: Float = 0f,
    val iphoneConnected: Boolean = false,
    val mediaTitle: String = "",
    val mediaArtist: String = "",
    val mediaAlbum: String = "",
    val mediaApp: String = "",
    val mediaPlaying: Boolean = false,
    val mediaElapsed: Int = 0,
    val mediaDuration: Int = 0,
    val phoneVolume: Int = -1,          // volume de l'iPhone en % (-1 : inconnu)
    val receivedAt: Long = System.currentTimeMillis(),
) {
    val tripAverage: Float get() = if (tripKm >= 0.5f) tripLitres * 100f / tripKm else 0f
    val totalAverage: Float get() = if (totalKm >= 1f) totalLitres * 100f / totalKm else 0f
    val anyDoorOpen: Boolean get() = doors.values.any { it }

    companion object {
        val CRUISE_NAMES = listOf("Arrêt", "Régulateur prêt", "Régulateur", "Régulateur en pause",
            "Limiteur prêt", "Limiteur", "Limiteur en pause")
        val DOOR_NAMES = linkedMapOf("doorFL" to "Avant gauche", "doorFR" to "Avant droite",
            "doorRL" to "Arrière gauche", "doorRR" to "Arrière droite", "trunk" to "Coffre", "hood" to "Capot")
        val LIGHT_NAMES = linkedMapOf("pos" to "Position", "low" to "Croisement", "high" to "Route",
            "fogFront" to "Antibrouillard AV", "fogRear" to "Antibrouillard AR", "turnL" to "Clignotant G",
            "turnR" to "Clignotant D")

        fun parse(text: String): Telemetry? = try {
            val j = JSONObject(text)
            val b = j.optJSONObject("body") ?: JSONObject()
            val f = j.optJSONObject("fuel") ?: JSONObject()
            val m = j.optJSONObject("media") ?: JSONObject()
            Telemetry(
                can = j.optBoolean("can"),
                rpm = j.optInt("rpm"),
                speed = j.optInt("speed"),
                coolant = j.optInt("coolant"),
                coolantValid = j.optBoolean("coolantValid", j.optBoolean("can")),
                throttle = j.optInt("tps"),
                steering = j.optDouble("steer", 0.0).toFloat(),
                gear = j.optInt("gear"),
                odometer = j.optLong("odometer"),
                belt = j.optInt("belt", -1),
                locked = j.optInt("locked", -1),
                cruiseState = j.optInt("cruiseState"),
                cruiseSpeed = j.optInt("cruiseSpd"),
                page = j.optInt("page"),
                doors = DOOR_NAMES.keys.associateWith { b.optBoolean(it) },
                lights = LIGHT_NAMES.keys.associateWith { b.optBoolean(it) },
                handbrake = b.optBoolean("handbrake"),
                brake = b.optBoolean("brakePedal"),
                reverse = b.optBoolean("reverse"),
                neutral = b.optBoolean("neutral"),
                fuelLevelValid = f.optBoolean("levelValid"),
                fuelLevel = f.optDouble("level", 0.0).toFloat(),
                tank = f.optInt("tank", 68),
                flowValid = f.optBoolean("flowValid"),
                flowLh = f.optDouble("flowLh", 0.0).toFloat(),
                l100 = f.optDouble("l100", 0.0).toFloat(),
                moving = f.optBoolean("moving"),
                range = f.optDouble("range", 0.0).toFloat(),
                tripKm = f.optDouble("tripKm", 0.0).toFloat(),
                tripLitres = f.optDouble("tripLitres", 0.0).toFloat(),
                tripMaxKmh = f.optDouble("tripMaxKmh", 0.0).toFloat(),
                tripSeconds = f.optLong("tripSeconds"),
                totalKm = j.optDouble("totalKm", 0.0).toFloat(),
                totalLitres = j.optDouble("totalLitres", 0.0).toFloat(),
                iphoneConnected = m.optBoolean("connected"),
                mediaTitle = m.optString("title"),
                mediaArtist = m.optString("artist"),
                mediaAlbum = m.optString("album"),
                mediaApp = m.optString("app"),
                mediaPlaying = m.optBoolean("playing"),
                mediaElapsed = m.optInt("elapsed"),
                mediaDuration = m.optInt("duration"),
                phoneVolume = m.optInt("volume", -1),
            )
        } catch (e: Exception) {
            null
        }
    }
}
