package com.lagunacockpit.autoradio

import android.content.Context
import android.content.Intent
import android.content.pm.PackageManager
import android.graphics.Bitmap
import android.graphics.Canvas
import android.graphics.drawable.BitmapDrawable
import android.graphics.drawable.Drawable
import androidx.compose.ui.graphics.ImageBitmap
import androidx.compose.ui.graphics.asImageBitmap

data class AppEntry(val label: String, val pkg: String, val activity: String, val icon: ImageBitmap)

/** Applis installées et favoris de l'écran d'accueil. */
object Apps {
    private const val PREFS = "lanceur"
    const val MAPS = "com.google.android.apps.maps"

    /** Ouvre Google Maps (reprend la navigation en cours s'il y en a une). */
    fun openMaps(context: Context) {
        context.packageManager.getLaunchIntentForPackage(MAPS)?.let {
            context.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED))
        }
    }

    fun list(context: Context): List<AppEntry> {
        val pm = context.packageManager
        val intent = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
        return pm.queryIntentActivities(intent, 0)
            .filter { it.activityInfo.packageName != context.packageName }
            .map {
                AppEntry(
                    label = it.loadLabel(pm).toString(),
                    pkg = it.activityInfo.packageName,
                    activity = it.activityInfo.name,
                    icon = toBitmap(it.loadIcon(pm)).asImageBitmap(),
                )
            }
            .sortedBy { it.label.lowercase() }
    }

    fun launch(context: Context, app: AppEntry) {
        val i = Intent(Intent.ACTION_MAIN).addCategory(Intent.CATEGORY_LAUNCHER)
            .setClassName(app.pkg, app.activity)
            .addFlags(Intent.FLAG_ACTIVITY_NEW_TASK or Intent.FLAG_ACTIVITY_RESET_TASK_IF_NEEDED)
        try { context.startActivity(i) } catch (_: Exception) {
            context.packageManager.getLaunchIntentForPackage(app.pkg)?.let {
                context.startActivity(it.addFlags(Intent.FLAG_ACTIVITY_NEW_TASK))
            }
        }
    }

    fun favorites(context: Context): List<String> {
        val p = context.getSharedPreferences(PREFS, Context.MODE_PRIVATE)
        // Google Maps ajouté une fois aux favoris de l'accueil (on peut l'enlever ensuite par appui long)
        if (!p.getBoolean("mapsAjoute", false)) {
            val now = (p.getString("favoris", "") ?: "").split(',').filter { it.isNotBlank() }.toMutableList()
            if (isInstalled(context, MAPS) && MAPS !in now) now.add(0, MAPS)
            p.edit().putString("favoris", now.joinToString(",")).putBoolean("mapsAjoute", true).apply()
        }
        return p.getString("favoris", "")!!.split(',').filter { it.isNotBlank() }
    }

    fun toggleFavorite(context: Context, pkg: String): List<String> {
        val now = favorites(context).toMutableList()
        if (!now.remove(pkg)) now.add(pkg)
        context.getSharedPreferences(PREFS, Context.MODE_PRIVATE).edit().putString("favoris", now.joinToString(",")).apply()
        return now
    }

    private fun toBitmap(d: Drawable): Bitmap {
        if (d is BitmapDrawable && d.bitmap != null) return d.bitmap
        val size = 144
        val b = Bitmap.createBitmap(size, size, Bitmap.Config.ARGB_8888)
        d.setBounds(0, 0, size, size)
        d.draw(Canvas(b))
        return b
    }

    fun isInstalled(context: Context, pkg: String) = try {
        context.packageManager.getPackageInfo(pkg, 0); true
    } catch (_: PackageManager.NameNotFoundException) { false }
}
