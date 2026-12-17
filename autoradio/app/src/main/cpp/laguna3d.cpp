// Pont entre l'appli et le moteur de rendu de l'écran ESP32 (core/car3d.cpp, copié tel quel) :
// même modèle, mêmes lumières, rendu ici en pleine résolution sur deux cœurs.
#include <jni.h>
#include <android/native_window_jni.h>
#include <stdlib.h>
#include <string.h>
#include <thread>
#include <vector>
#include "core/car3d.h"

static CarRenderer* renderer = nullptr;
static std::vector<Color> image, background;
static std::vector<uint32_t> background32;   // le même fond en 8 bits par couleur (ABGR), sans palier
static int bgW = 0, bgH = 0, bgTop = -1, bgBottom = -1;
static const size_t BAND = 1 << 17;

static Color c565(int argb) {
    return (Color)((((argb >> 16) & 0xF8) << 8) | (((argb >> 8) & 0xFC) << 3) | ((argb & 0xFF) >> 3));
}

static void parallel(CarRenderer* r, CarRenderer::Job job) {
    std::thread other([r, job] { (r->*job)(1, 2); });
    (r->*job)(0, 2);
    other.join();
}

static void makeBackground(int w, int h, int top, int bottom) {
    if (w == bgW && h == bgH && top == bgTop && bottom == bgBottom) return;
    bgW = w; bgH = h; bgTop = top; bgBottom = bottom;
    background.resize((size_t)w * h);
    background32.resize((size_t)w * h);
    for (int y = 0; y < h; y++) {
        float k = h > 1 ? y / (float)(h - 1) : 0;
        int r = (int)(((top >> 16) & 255) * (1 - k) + ((bottom >> 16) & 255) * k);
        int g = (int)(((top >> 8) & 255) * (1 - k) + ((bottom >> 8) & 255) * k);
        int b = (int)((top & 255) * (1 - k) + (bottom & 255) * k);
        Color c = c565((r << 16) | (g << 8) | b);
        uint32_t c32 = 0xFF000000u | (b << 16) | (g << 8) | r;
        for (int x = 0; x < w; x++) { background[(size_t)y * w + x] = c; background32[(size_t)y * w + x] = c32; }
    }
}

extern "C" JNIEXPORT jboolean JNICALL
Java_com_lagunacockpit_autoradio_CarNative_render(JNIEnv* env, jclass, jobject surface, jfloatArray openArr, jint flags,
                                                  jfloat yaw, jfloat pitch, jfloat dist, jint accent, jint top, jint bottom,
                                                  jfloat wheelAngle, jfloat roadPos, jfloat road) {
    if (!renderer) {
        renderer = new CarRenderer();
        renderer->init(malloc(BAND * 4), malloc(BAND * 4), BAND, malloc(CarRenderer::workSize()));
        renderer->parallel = parallel;
    }
    ANativeWindow* win = ANativeWindow_fromSurface(env, surface);
    if (!win) return false;
    int w = ANativeWindow_getWidth(win), h = ANativeWindow_getHeight(win);
    if (w <= 0 || h <= 0) { ANativeWindow_release(win); return false; }
    ANativeWindow_setBuffersGeometry(win, w, h, WINDOW_FORMAT_RGBA_8888);

    CarPose pose;
    jfloat* o = env->GetFloatArrayElements(openArr, nullptr);
    for (int i = 0; i < 6; i++) pose.open[i] = o[i];
    env->ReleaseFloatArrayElements(openArr, o, JNI_ABORT);
    pose.pos = flags & 1; pose.low = flags & 2; pose.high = flags & 4; pose.fogF = flags & 8; pose.fogR = flags & 16;
    pose.brake = flags & 32; pose.reverse = flags & 64; pose.turnL = flags & 128; pose.turnR = flags & 256;
    pose.stand = flags & 512;
    pose.wheelAngle = wheelAngle; pose.roadPos = roadPos; pose.road = road;
    Camera cam;
    cam.yaw = yaw; cam.pitch = pitch; cam.dist = dist;

    makeBackground(w, h, top, bottom);
    image = background;
    Canvas cv(image.data(), w, h);
    Rect all(0, 0, w, h), drawn = all;
    renderer->render(cv, all, pose, cam, background.data(), c565(accent), 1, &drawn);

    ANativeWindow_Buffer buf;
    if (ANativeWindow_lock(win, &buf, nullptr) == 0) {
        int cw = w < buf.width ? w : buf.width;
        for (int y = 0; y < h && y < buf.height; y++) {
            uint32_t* dst = (uint32_t*)buf.bits + (size_t)y * buf.stride;
            const Color* src = &image[(size_t)y * w];
            const Color* bg = &background[(size_t)y * w];
            const uint32_t* bg32 = &background32[(size_t)y * w];
            for (int x = 0; x < cw; x++) {
                Color c = src[x];
                if (c == bg[x]) { dst[x] = bg32[x]; continue; }
                uint32_t r = c >> 11, g = (c >> 5) & 63, b = c & 31;
                dst[x] = 0xFF000000u | ((b << 3 | b >> 2) << 16) | ((g << 2 | g >> 4) << 8) | (r << 3 | r >> 2);
            }
        }
        ANativeWindow_unlockAndPost(win);
    }
    ANativeWindow_release(win);
    return true;
}
