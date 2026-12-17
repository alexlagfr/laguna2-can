#include "sprites.h"
#include "../assets/car_sprites.h"

const SpriteImage& spriteBody(int view) { return SPRITE_BODY[view]; }
const SpriteImage& spriteLayer(int view, int layer) { return SPRITE_LAYERS[view][layer]; }

int spriteLayers(const CarPose& p, int* out) {
    bool lit = p.pos || p.low || p.high;
    int n = 0;
    if (p.high) out[n++] = SL_HIGH;
    else if (p.low) out[n++] = SL_LOW;
    else if (p.pos) out[n++] = SL_POS;
    if (p.brake) out[n++] = lit ? SL_BRAKE_LIT : SL_BRAKE;
    if (p.turnL) out[n++] = lit ? SL_TURNL_LIT : SL_TURNL;
    if (p.turnR) out[n++] = lit ? SL_TURNR_LIT : SL_TURNR;
    if (p.reverse) out[n++] = SL_REV;
    if (p.fogF) out[n++] = SL_FOGF;
    if (p.fogR) out[n++] = SL_FOGR;
    return n;
}

// Format : pour chaque ligne, des segments [sauté, nb opaques, nb mêlés] puis les couleurs (et l'opacité des mêlés)
void spriteDrawBody(int view, Color* buf, int stride, int ox, int oy, const Rect& clip, uint8_t* mask) {
    const SpriteImage& s = SPRITE_BODY[view];
    const uint16_t* d = s.data;
    for (int row = 0; row < s.h; row++) {
        int y = oy + s.y + row, x = ox + s.x, end = x + s.w;
        bool visible = y >= clip.y && y < clip.bottom();
        Color* line = visible ? buf + y * stride : nullptr;
        uint8_t* m = visible && mask ? mask + (y - clip.y) * clip.w - clip.x : nullptr;
        while (x < end) {
            int skip = d[0], solid = d[1], blend = d[2];
            d += 3;
            x += skip;
            if (visible) {
                int a = x < clip.x ? clip.x : x, b = x + solid > clip.right() ? clip.right() : x + solid;
                if (b > a) {
                    memcpy(line + a, d + (a - x), (b - a) * sizeof(Color));
                    if (m) memset(m + a, 1, b - a);
                }
            }
            d += solid;
            x += solid;
            for (int i = 0; i < blend; i++, x++, d += 2) {
                if (!visible || x < clip.x || x >= clip.right()) continue;
                uint16_t c = d[0];
                int keep = 256 - d[1], bg = line[x];
                int r = (c >> 11) + (((bg >> 11) * keep) >> 8), g = ((c >> 5) & 63) + ((((bg >> 5) & 63) * keep) >> 8),
                    bl = (c & 31) + (((bg & 31) * keep) >> 8);
                line[x] = (Color)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (bl > 31 ? 31 : bl));
                if (m && d[1] > 60) m[x] = 1;
            }
        }
    }
}

// Format : suites [x, y, n] puis n écarts signés (5, 6, 5 bits, au pas de 2)
void spriteDrawLayer(int view, int layer, Color* buf, int stride, int ox, int oy, const Rect& clip) {
    const SpriteImage& s = SPRITE_LAYERS[view][layer];
    const uint16_t *d = s.data, *stop = d + s.words;
    while (d < stop) {
        int x = ox + d[0] - 1024, y = oy + d[1] - 1024, n = d[2];
        d += 3;
        if (y >= clip.y && y < clip.bottom()) {
            Color* line = buf + y * stride;
            for (int i = 0; i < n; i++) {
                int px = x + i;
                if (px < clip.x || px >= clip.right()) continue;
                int v = d[i], c = line[px];
                int r = (c >> 11) + (((v >> 11) ^ 16) - 16) * 2, g = ((c >> 5) & 63) + ((((v >> 5) & 63) ^ 32) - 32) * 2,
                    b = (c & 31) + (((v & 31) ^ 16) - 16) * 2;
                r = r < 0 ? 0 : (r > 31 ? 31 : r);
                g = g < 0 ? 0 : (g > 63 ? 63 : g);
                b = b < 0 ? 0 : (b > 31 ? 31 : b);
                line[px] = (Color)(r << 11 | g << 5 | b);
            }
        }
        d += n;
    }
}
