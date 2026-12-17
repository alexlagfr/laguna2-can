package com.lagunacockpit.autoradio

import android.bluetooth.BluetoothAdapter
import android.bluetooth.BluetoothDevice
import android.bluetooth.BluetoothProfile
import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent
import android.content.IntentFilter
import android.net.ConnectivityManager
import android.net.NetworkCapabilities
import android.util.Log
import kotlinx.coroutines.delay
import kotlinx.coroutines.flow.MutableStateFlow
import kotlinx.coroutines.flow.StateFlow

/**
 * Partage de connexion de l'iPhone par Bluetooth (profil PAN) : l'autoradio s'y connecte tout seul
 * dès qu'il n'a plus Internet, et dès que l'iPhone apparaît en Bluetooth.
 * Sur l'iPhone : Réglages > Partage de connexion > « Autoriser d'autres utilisateurs » doit être activé.
 */
object Tethering {
    private const val TAG = "Partage"
    private const val PAN = 5   // BluetoothProfile.PAN (caché)
    private const val PREFS = "partage"
    const val DEFAULT_NAME = ""   // vide : premier iPhone appairé

    private val _status = MutableStateFlow("")
    val status: StateFlow<String> = _status

    @Volatile private var pan: BluetoothProfile? = null
    private var lastTry = 0L

    fun enabled(c: Context) = c.getSharedPreferences(PREFS, 0).getBoolean("on", true)
    fun phoneName(c: Context) = c.getSharedPreferences(PREFS, 0).getString("name", DEFAULT_NAME) ?: DEFAULT_NAME
    fun configure(c: Context, name: String, on: Boolean) {
        c.getSharedPreferences(PREFS, 0).edit().putString("name", name).putBoolean("on", on).apply()
        lastTry = 0
        check(c)
    }

    /** Appareils appairés à l'autoradio (pour le choix du téléphone). */
    fun bonded(): List<String> = try {
        BluetoothAdapter.getDefaultAdapter()?.bondedDevices?.mapNotNull { it.name }?.sorted() ?: emptyList()
    } catch (e: SecurityException) { emptyList() }

    private fun same(a: String, b: String) = if (b.isBlank()) a.contains("iphone", true)
        else a.replace('’', '\'').trim().equals(b.replace('’', '\'').trim(), true)

    private fun phone(c: Context): BluetoothDevice? = try {
        BluetoothAdapter.getDefaultAdapter()?.bondedDevices?.firstOrNull { same(it.name ?: "", phoneName(c)) }
    } catch (e: SecurityException) { null }

    private fun online(c: Context): Boolean {
        val cm = c.getSystemService(ConnectivityManager::class.java) ?: return false
        val caps = cm.getNetworkCapabilities(cm.activeNetwork ?: return false) ?: return false
        return caps.hasCapability(NetworkCapabilities.NET_CAPABILITY_INTERNET)
    }

    suspend fun watch(c: Context) {
        val adapter = BluetoothAdapter.getDefaultAdapter() ?: run { _status.value = "Pas de Bluetooth"; return }
        adapter.getProfileProxy(c, object : BluetoothProfile.ServiceListener {
            override fun onServiceConnected(profile: Int, proxy: BluetoothProfile) { pan = proxy; check(c) }
            override fun onServiceDisconnected(profile: Int) { pan = null }
        }, PAN)
        // l'iPhone arrive à portée (il se connecte à l'autoradio pour la musique ou CarPlay) : on enchaîne aussitôt
        c.registerReceiver(object : BroadcastReceiver() {
            override fun onReceive(ctx: Context, i: Intent) {
                val d: BluetoothDevice? = i.getParcelableExtra(BluetoothDevice.EXTRA_DEVICE)
                if (i.action == BluetoothAdapter.ACTION_STATE_CHANGED || (d != null && same(d.name ?: "", phoneName(ctx)))) {
                    lastTry = 0
                    check(ctx)
                }
            }
        }, IntentFilter().apply {
            addAction(BluetoothDevice.ACTION_ACL_CONNECTED)
            addAction(BluetoothDevice.ACTION_ACL_DISCONNECTED)
            addAction(BluetoothAdapter.ACTION_STATE_CHANGED)
        })
        while (true) {
            check(c)
            delay(20_000)
        }
    }

    @Synchronized fun check(c: Context) {
        try {
            if (!enabled(c)) { _status.value = "Désactivé"; return }
            val adapter = BluetoothAdapter.getDefaultAdapter() ?: return
            if (!adapter.isEnabled) {
                _status.value = "Activation du Bluetooth…"
                adapter.enable()
                return
            }
            val dev = phone(c) ?: run { _status.value = "« ${phoneName(c).ifBlank { "iPhone" }} » n'est pas appairé à l'autoradio"; return }
            val p = pan ?: run { _status.value = "Bluetooth en préparation…"; return }
            when (p.getConnectionState(dev)) {
                BluetoothProfile.STATE_CONNECTED -> { _status.value = "Connecté au partage de ${dev.name}"; return }
                BluetoothProfile.STATE_CONNECTING -> { _status.value = "Connexion à ${dev.name}…"; return }
            }
            if (online(c)) { _status.value = "Internet déjà disponible (sans le partage Bluetooth)"; return }
            val now = System.currentTimeMillis()
            if (now - lastTry < 15_000) return
            lastTry = now
            val ok = p.javaClass.getMethod("connect", BluetoothDevice::class.java).invoke(p, dev) as? Boolean ?: false
            _status.value = if (ok) "Connexion à ${dev.name}…" else "Échec : partage de connexion actif sur l'iPhone ?"
            Log.i(TAG, "connexion PAN à ${dev.address} : $ok")
        } catch (e: Exception) {
            _status.value = "Erreur : ${e.javaClass.simpleName} ${e.message ?: ""}"
            Log.w(TAG, "partage Bluetooth", e)
        }
    }

    /** Diagnostic (adb) : coupe le partage pour vérifier la reconnexion automatique. */
    fun dropForTest(c: Context) {
        val dev = phone(c) ?: return
        val p = pan ?: return
        try {
            val ok = p.javaClass.getMethod("disconnect", BluetoothDevice::class.java).invoke(p, dev)
            Log.i(TAG, "test : déconnexion PAN $ok")
            lastTry = 0
        } catch (e: Exception) { Log.w(TAG, "test", e) }
    }
}
