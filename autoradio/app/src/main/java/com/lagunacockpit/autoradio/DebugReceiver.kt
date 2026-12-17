package com.lagunacockpit.autoradio

import android.content.BroadcastReceiver
import android.content.Context
import android.content.Intent

/**
 * Diagnostic depuis un PC (adb) : am broadcast -a com.lagunacockpit.autoradio.ECRAN --es cmd STAT
 * Réservé au shell adb (permission DUMP). La réponse de l'écran arrive dans logcat, étiquette « Ecran ».
 */
class DebugReceiver : BroadcastReceiver() {
    override fun onReceive(context: Context, intent: Intent) {
        val cmd = intent.getStringExtra("cmd")?.takeIf { it.isNotBlank() && it.length < 400 } ?: return
        // « @ota fichier » : firmware poussé par adb dans /sdcard/Android/data/<appli>/files/
        if (cmd.startsWith("@ota ")) {
            val dir = context.getExternalFilesDir(null) ?: return
            val f = java.io.File(dir, cmd.removePrefix("@ota ").trim().substringAfterLast('/'))
            if (f.isFile) ScreenLink.updateFirmware(f)
            return
        }
        // « @cp méthode arg… » : CarplayManager ; « @cp show url » : réaffiche sur la dernière surface
        if (cmd.startsWith("@cp ")) {
            val a = cmd.removePrefix("@cp ").trim().split(' ')
            if (a[0] == "reconnect") CarplayNav.reconnect()
            else if (a[0] == "res") CarplayNav.setResolution(a[1].toInt(), a[2].toInt())
            else if (a[0] == "show") CarplayNav.lastSurface?.let { CarplayNav.show(it, a[1]) }
            else CarplayNav.call(a[0], a.drop(1))
            return
        }
        if (cmd == "@pan-test") { Tethering.dropForTest(context); return }
        ScreenLink.raw(cmd)
    }
}
