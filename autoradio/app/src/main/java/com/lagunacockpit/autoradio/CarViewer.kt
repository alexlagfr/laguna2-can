package com.lagunacockpit.autoradio

import android.content.Context
import android.graphics.SurfaceTexture
import android.os.Handler
import android.os.HandlerThread
import android.view.Choreographer
import android.view.Surface
import android.view.TextureView

/**
 * Vue de la voiture : le rendu de l'écran ESP32, en pleine résolution, sur un fil à part.
 * N'affiche une nouvelle image que si quelque chose a changé (animation, clignotant, doigt).
 */
class CarViewer(context: Context, private val bgTop: Int, private val bgBottom: Int, private val accent: Int) :
    TextureView(context), TextureView.SurfaceTextureListener {

    private var surface: Surface? = null
    private var thread: HandlerThread? = null
    private var handler: Handler? = null
    private var last: CarScene.Frame? = null
    private var top = bgTop
    private var bottom = bgBottom
    @Volatile private var running = false
    @Volatile private var visible = true

    init {
        surfaceTextureListener = this
        isOpaque = true
        addOnLayoutChangeListener { v, _, _, _, _, _, _, _, _ -> gradient(v) }
    }

    // fond de l'appli (dégradé vertical sur tout l'écran) à l'endroit de la vue, pour qu'elle s'y fonde
    private fun gradient(v: android.view.View) {
        val loc = IntArray(2)
        v.getLocationInWindow(loc)
        val h = v.rootView.height.coerceAtLeast(1).toFloat()
        top = mix(bgTop, bgBottom, loc[1] / h)
        bottom = mix(bgTop, bgBottom, (loc[1] + v.height) / h)
        last = null
    }

    private fun mix(a: Int, b: Int, k: Float): Int {
        val q = k.coerceIn(0f, 1f)
        fun ch(s: Int) = (((a shr s) and 255) * (1 - q) + ((b shr s) and 255) * q).toInt() shl s
        return ch(16) or ch(8) or ch(0)
    }

    override fun onWindowVisibilityChanged(visibility: Int) {
        super.onWindowVisibilityChanged(visibility)
        visible = visibility == VISIBLE
    }

    private var drawnAt = 0L
    private val tick = object : Choreographer.FrameCallback {
        override fun doFrame(frameTimeNanos: Long) {
            if (!running) return
            val s = surface ?: return
            // appli cachée (CarPlay devant, par exemple) : ne rien calculer, surtout en roulant
            if (!visible) { Choreographer.getInstance().postFrameCallbackDelayed(this, 300); return }
            // en roulant l'animation est permanente : 30 images par seconde suffisent et ménagent l'autoradio
            val ns = frameTimeNanos - drawnAt
            if (ns in 0 until 28_000_000L) { Choreographer.getInstance().postFrameCallback(this); return }
            val (f, moving) = CarScene.frame(System.currentTimeMillis())
            if (!f.same(last)) {
                synchronized(CarNative) {
                    CarNative.render(s, f.open, f.flags, f.cam.yaw, f.cam.pitch, f.cam.dist, accent, top, bottom,
                        f.wheel, f.roadPos, f.road)
                }
                last = f
                if (f.road > 0f) drawnAt = frameTimeNanos
            }
            // au repos : on regarde 10 fois par seconde si la voiture a changé
            if (moving) Choreographer.getInstance().postFrameCallback(this)
            else Choreographer.getInstance().postFrameCallbackDelayed(this, 100)
        }
    }

    override fun onSurfaceTextureAvailable(st: SurfaceTexture, width: Int, height: Int) {
        surface = Surface(st)
        last = null
        val t = HandlerThread("voiture3d", android.os.Process.THREAD_PRIORITY_DISPLAY).also { it.start() }
        thread = t
        handler = Handler(t.looper).also { h -> running = true; h.post { Choreographer.getInstance().postFrameCallback(tick) } }
    }

    override fun onSurfaceTextureSizeChanged(st: SurfaceTexture, width: Int, height: Int) {
        handler?.post { last = null }
    }

    override fun onSurfaceTextureDestroyed(st: SurfaceTexture): Boolean {
        running = false
        val t = thread
        handler?.post { surface?.release(); surface = null }
        t?.quitSafely()
        t?.join(500)
        thread = null
        handler = null
        return true
    }

    override fun onSurfaceTextureUpdated(st: SurfaceTexture) {}
}
