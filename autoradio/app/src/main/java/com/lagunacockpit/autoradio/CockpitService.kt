package com.lagunacockpit.autoradio

import android.app.Notification
import android.app.NotificationChannel
import android.app.NotificationManager
import android.app.PendingIntent
import android.app.Service
import android.content.Context
import android.content.Intent
import android.content.pm.ServiceInfo
import android.os.Build
import android.os.IBinder
import kotlinx.coroutines.CoroutineScope
import kotlinx.coroutines.Dispatchers
import kotlinx.coroutines.SupervisorJob
import kotlinx.coroutines.cancel
import kotlinx.coroutines.delay
import kotlinx.coroutines.launch
import kotlinx.coroutines.withContext

/** Tourne en permanence : liaison avec l'écran et météo, même quand une autre appli est au premier plan. */
class CockpitService : Service() {
    private val scope = CoroutineScope(SupervisorJob() + Dispatchers.IO)

    override fun onCreate() {
        super.onCreate()
        val nm = getSystemService(NotificationManager::class.java)
        nm.createNotificationChannel(NotificationChannel(CHANNEL, "Liaison écran", NotificationManager.IMPORTANCE_MIN))
        val open = PendingIntent.getActivity(this, 0, Intent(this, MainActivity::class.java),
            PendingIntent.FLAG_IMMUTABLE)
        val n = Notification.Builder(this, CHANNEL)
            .setContentTitle("Laguna")
            .setContentText("Liaison avec l'écran du tableau de bord")
            .setSmallIcon(R.drawable.ic_launcher)
            .setContentIntent(open)
            .setOngoing(true)
            .build()
        if (Build.VERSION.SDK_INT >= 29) startForeground(1, n, ServiceInfo.FOREGROUND_SERVICE_TYPE_CONNECTED_DEVICE)
        else startForeground(1, n)

        ScreenLink.start(this)
        Hass.startLocation(this)
        scope.launch { Volume.watch(this@CockpitService) }
        scope.launch(Dispatchers.Main) { Tethering.watch(this@CockpitService) }
        CarplayNav.appContext = applicationContext
        scope.launch {
            while (true) {
                kotlinx.coroutines.delay(15_000)
                CarplayNav.keepFormat()
            }
        }
        // sortie de veille (contact mis) : toujours revenir sur l'accueil du lanceur Laguna
        registerReceiver(object : android.content.BroadcastReceiver() {
            override fun onReceive(c: android.content.Context, i: android.content.Intent) { wokeUp("écran allumé") }
        }, android.content.IntentFilter(android.content.Intent.ACTION_SCREEN_ON))
        scope.launch {
            // en veille profonde, uptime s'arrête mais pas elapsedRealtime : un écart qui grandit = réveil
            var slept = android.os.SystemClock.elapsedRealtime() - android.os.SystemClock.uptimeMillis()
            while (true) {
                kotlinx.coroutines.delay(1000)
                val now = android.os.SystemClock.elapsedRealtime() - android.os.SystemClock.uptimeMillis()
                if (now - slept > 15_000) withContext(Dispatchers.Main) { wokeUp("veille de ${(now - slept) / 1000} s") }
                slept = now
            }
        }
        // l'appli CarPlay d'origine étire l'image : dès qu'elle s'ouvre, c'est la Laguna qui affiche CarPlay
        scope.launch {
            try { Runtime.getRuntime().exec(arrayOf("su", "0", "appops", "set", packageName, "GET_USAGE_STATS", "allow")).waitFor() } catch (_: Exception) {}
            while (true) {
                kotlinx.coroutines.delay(700)
                try { if (CarplayNav.nativeInFront(this@CockpitService)) withContext(Dispatchers.Main) {
                    // juste après la mise du contact : on reste sur l'accueil du lanceur
                    if (android.os.SystemClock.elapsedRealtime() - lastWake < 60_000) { lastWake -= 10_000; wokeUp("CarPlay ouvert au réveil") }
                    else CarplayNav.takeOver(this@CockpitService)
                } }
                catch (e: Exception) { }
            }
        }
        scope.launch {
            while (true) {
                Hass.tick(this@CockpitService)
                delay(5_000)
            }
        }
        scope.launch {
            while (true) {
                // toutes les minutes : nouvelle météo si besoin (15 min ou 3 km), puis envoi à l'écran
                if (Weather.stale(this@CockpitService)) Weather.refresh(this@CockpitService)
                Weather.sendToScreen()
                delay(60_000)
            }
        }
    }

    override fun onStartCommand(intent: Intent?, flags: Int, startId: Int) = START_STICKY
    override fun onBind(intent: Intent?): IBinder? = null
    override fun onDestroy() {
        scope.cancel()
        super.onDestroy()
    }

    companion object {
        private const val CHANNEL = "liaison"
        fun start(context: Context) {
            context.startForegroundService(Intent(context, CockpitService::class.java))
        }
    }

    private var lastWake = 0L
    private fun wokeUp(why: String) {
        val t = android.os.SystemClock.elapsedRealtime()
        if (t - lastWake < 10_000) return
        lastWake = t
        android.util.Log.i("Cockpit", "réveil ($why) : retour au lanceur")
        CarplayNav.fullscreen.value = false
        startActivity(android.content.Intent(this, MainActivity::class.java).putExtra("tab", "HOME")
            .addFlags(android.content.Intent.FLAG_ACTIVITY_NEW_TASK or android.content.Intent.FLAG_ACTIVITY_REORDER_TO_FRONT))
    }
}
