package com.lagunacockpit.autoradio

import android.accessibilityservice.AccessibilityService
import android.view.accessibility.AccessibilityEvent
import android.view.accessibility.AccessibilityNodeInfo

/**
 * Lit la fenêtre de volume de l'autoradio (celle qui s'affiche quand on tourne le bouton) :
 * un nombre de 0 à 40 ou une barre de réglage, dans une fenêtre dont le nom évoque le volume.
 * Ne garde rien d'autre : pour le diagnostic, seuls le nom de l'appli, de la fenêtre et les nombres sont notés.
 */
class VolumeAccessibility : AccessibilityService() {

    private val volumeWords = Regex("vol|音量|sound|audio", RegexOption.IGNORE_CASE)

    override fun onAccessibilityEvent(e: AccessibilityEvent) {
        val pkg = e.packageName?.toString() ?: return
        if (pkg == packageName) return
        val cls = e.className?.toString() ?: ""
        val numbers = ArrayList<Int>()
        val ranges = ArrayList<Pair<Float, Float>>()
        var volumeHint = volumeWords.containsMatchIn(cls)
        val texts = e.text.mapNotNull { it?.toString() }.toMutableList()
        val root = e.source
        if (root != null) {
            walk(root, 0, texts, ranges) { id -> if (volumeWords.containsMatchIn(id)) volumeHint = true }
        }
        for (t in texts) {
            if (volumeWords.containsMatchIn(t)) volumeHint = true
            t.trim().toIntOrNull()?.let { if (it in 0..100) numbers += it }
        }
        if (numbers.isEmpty() && ranges.isEmpty()) return
        Volume.fromScreen(pkg, cls, numbers, ranges, volumeHint)
    }

    private fun walk(n: AccessibilityNodeInfo, depth: Int, texts: MutableList<String>, ranges: MutableList<Pair<Float, Float>>,
                     onId: (String) -> Unit) {
        if (depth > 12 || texts.size > 60) return
        n.text?.toString()?.let { texts += it }
        n.contentDescription?.toString()?.let { texts += it }
        n.viewIdResourceName?.let(onId)
        n.className?.toString()?.let(onId)
        n.rangeInfo?.let { r -> if (r.max > r.min) ranges += (r.current - r.min) to (r.max - r.min) }
        for (i in 0 until n.childCount) n.getChild(i)?.let { walk(it, depth + 1, texts, ranges, onId) }
    }

    override fun onInterrupt() {}
}
