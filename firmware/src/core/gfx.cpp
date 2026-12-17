#include "gfx.h"
#include <math.h>
#include <string.h>

volatile const uint8_t* busBusy = nullptr;
void (*traceHook)(const char*) = nullptr;

static inline int imin(int a, int b) { return a < b ? a : b; }
static inline int imax(int a, int b) { return a > b ? a : b; }
static inline float clamp01(float v) { return v < 0 ? 0 : (v > 1 ? 1 : v); }

void Canvas::setClip(const Rect& r) {
    int x0 = imax(0, r.x), y0 = imax(0, r.y), x1 = imin(w, r.right()), y1 = imin(h, r.bottom());
    clip = Rect(x0, y0, imax(0, x1 - x0), imax(0, y1 - y0));
}

void Canvas::blend(int x, int y, Color c, int a) {
    if (x < clip.x || y < clip.y || x >= clip.right() || y >= clip.bottom()) return;
    Color* p = px + y * w + x;
    *p = mix(*p, c, a);
}

void Canvas::fill(const Rect& r, Color c) {
    int x0 = imax(clip.x, r.x), y0 = imax(clip.y, r.y);
    int x1 = imin(clip.right(), r.right()), y1 = imin(clip.bottom(), r.bottom());
    for (int y = y0; y < y1; y++) {
        Color* p = px + y * w + x0;
        for (int x = x0; x < x1; x++) *p++ = c;
    }
}

void Canvas::fillAlpha(const Rect& r, Color c, int a) {
    int x0 = imax(clip.x, r.x), y0 = imax(clip.y, r.y);
    int x1 = imin(clip.right(), r.right()), y1 = imin(clip.bottom(), r.bottom());
    for (int y = y0; y < y1; y++) {
        Color* p = px + y * w + x0;
        for (int x = x0; x < x1; x++, p++) *p = mix(*p, c, a);
    }
}

void Canvas::gradientV(const Rect& r, Color top, Color bottom) {
    for (int y = 0; y < r.h; y++) {
        // tramage ordonné pour éviter les bandes en RGB565
        int a = r.h > 1 ? y * 255 * 4 / (r.h - 1) : 0;
        Color c0 = mix(top, bottom, a / 4), c1 = mix(top, bottom, imin(255, a / 4 + 6));
        int yy = r.y + y;
        if (yy < clip.y || yy >= clip.bottom()) continue;
        int x0 = imax(clip.x, r.x), x1 = imin(clip.right(), r.right());
        Color* p = px + yy * w + x0;
        uint32_t pair = (((x0 ^ yy) & 1) ? (c1 | ((uint32_t)c0 << 16)) : (c0 | ((uint32_t)c1 << 16)));
        int len = x1 - x0, i = 0;
        for (; i + 1 < len; i += 2) memcpy(p + i, &pair, 4);
        if (i < len) p[i] = (Color)pair;
    }
}

void Canvas::roundRect(const Rect& r, int radius, Color c, int a) {
    if (r.w <= 0 || r.h <= 0) return;
    radius = imin(radius, imin(r.w, r.h) / 2);
    for (int y = imax(r.y, clip.y); y < imin(r.bottom(), clip.bottom()); y++) {
        int dy = 0;
        if (y < r.y + radius) dy = r.y + radius - y;
        else if (y >= r.bottom() - radius) dy = y - (r.bottom() - radius - 1);
        int x0 = imax(r.x, clip.x), x1 = imin(r.right(), clip.right());
        Color* p = px + y * w + x0;
        for (int x = x0; x < x1; x++, p++) {
            int cov = a;
            if (dy > 0) {
                int dx = 0;
                if (x < r.x + radius) dx = r.x + radius - x;
                else if (x >= r.right() - radius) dx = x - (r.right() - radius - 1);
                if (dx > 0) {
                    float d = sqrtf((float)((dx - 0.5f) * (dx - 0.5f) + (dy - 0.5f) * (dy - 0.5f)));
                    cov = (int)(a * clamp01(radius - d + 0.5f));
                }
            }
            *p = mix(*p, c, cov);
        }
    }
}

__attribute__((optimize("Os")))   // -O2 fait planter le compilateur xtensa sur cette fonction
void Canvas::roundFrame(const Rect& r, int radius, int thick, Color c) {
    float hx = r.w / 2.0f, hy = r.h / 2.0f;
    float ccx = r.x + hx, ccy = r.y + hy;
    for (int y = imax(r.y, clip.y); y < imin(r.bottom(), clip.bottom()); y++) {
        for (int x = imax(r.x, clip.x); x < imin(r.right(), clip.right()); x++) {
            // seuls les bords et les coins sont concernés
            if (x >= r.x + radius && x < r.right() - radius && y >= r.y + thick && y < r.bottom() - thick) {
                x = r.right() - radius - 1;
                continue;
            }
            float qx = fabsf(x + 0.5f - ccx) - (hx - radius);
            float qy = fabsf(y + 0.5f - ccy) - (hy - radius);
            float ox = qx > 0 ? qx : 0, oy = qy > 0 ? qy : 0;
            float in = qx > qy ? qx : qy;
            float d = sqrtf(ox * ox + oy * oy) + (in < 0 ? in : 0) - radius;
            float cov = clamp01(0.5f - d) * clamp01(d + thick + 0.5f);
            if (cov > 0) blend(x, y, c, (int)(cov * 255));
        }
    }
}

void Canvas::disc(float cx, float cy, float rad, Color c, int a) {
    for (int y = (int)(cy - rad - 1); y <= (int)(cy + rad + 1); y++)
        for (int x = (int)(cx - rad - 1); x <= (int)(cx + rad + 1); x++) {
            float d = sqrtf((x + 0.5f - cx) * (x + 0.5f - cx) + (y + 0.5f - cy) * (y + 0.5f - cy));
            float cov = clamp01(rad - d + 0.5f);
            if (cov > 0) blend(x, y, c, (int)(cov * a));
        }
}

void Canvas::line(float x0, float y0, float x1, float y1, float width, Color c, int a) {
    float r = width / 2;
    int bx0 = imax(clip.x, (int)floorf(fminf(x0, x1) - r - 1)), bx1 = imin(clip.right() - 1, (int)ceilf(fmaxf(x0, x1) + r + 1));
    int by0 = imax(clip.y, (int)floorf(fminf(y0, y1) - r - 1)), by1 = imin(clip.bottom() - 1, (int)ceilf(fmaxf(y0, y1) + r + 1));
    float dx = x1 - x0, dy = y1 - y0, l2 = dx * dx + dy * dy;
    for (int y = by0; y <= by1; y++)
        for (int x = bx0; x <= bx1; x++) {
            float pxx = x + 0.5f - x0, pyy = y + 0.5f - y0;
            float t = l2 > 0 ? clamp01((pxx * dx + pyy * dy) / l2) : 0;
            float ex = pxx - dx * t, ey = pyy - dy * t;
            float cov = clamp01(r - sqrtf(ex * ex + ey * ey) + 0.5f);
            if (cov > 0) blend(x, y, c, (int)(cov * a));
        }
}

void Canvas::arc(float cx, float cy, float rIn, float rOut, float a0, float a1, Color c, int a) {
    if (a1 <= a0) return;
    float span = a1 - a0;
    const float D2R = 0.0174532925f;
    float sx = cosf(a0 * D2R), sy = sinf(a0 * D2R), ex = cosf(a1 * D2R), ey = sinf(a1 * D2R);
    float o2 = (rOut + 1) * (rOut + 1), i2 = rIn > 1 ? (rIn - 1) * (rIn - 1) : 0;
    for (int y = imax(clip.y, (int)(cy - rOut - 1)); y <= imin(clip.bottom() - 1, (int)(cy + rOut + 1)); y++) {
        float dy = y + 0.5f - cy;
        if (dy * dy > o2) continue;
        float outer = sqrtf(o2 - dy * dy), inner = i2 > dy * dy ? sqrtf(i2 - dy * dy) : 0;
        int first = imax(clip.x, (int)(cx - outer - 1)), last = imin(clip.right() - 1, (int)(cx + outer + 1));
        int holeL = (int)(cx - inner) + 1, holeR = (int)(cx + inner) - 1;      // intérieur du trou : rien à faire
        for (int x = first; x <= last; x++) {
            if (x > holeL && x < holeR) { x = holeR - 1; continue; }
            float dx = x + 0.5f - cx, d2 = dx * dx + dy * dy;
            if (d2 > o2 || d2 < i2) continue;
            // distance signée aux deux bords angulaires (positive à l'intérieur)
            float s0 = sx * dy - sy * dx;
            float s1 = dx * ey - dy * ex;
            float ang = span <= 180 ? fminf(s0, s1) : fmaxf(s0, s1);
            float cov = clamp01(ang + 0.5f);
            if (cov <= 0) continue;
            if (cov >= 1 && a >= 255 && d2 >= (rIn + 0.5f) * (rIn + 0.5f) && d2 <= (rOut - 0.5f) * (rOut - 0.5f)) {
                px[y * w + x] = c;
                continue;
            }
            float d = sqrtf(d2);
            cov *= clamp01(rOut - d + 0.5f) * clamp01(d - rIn + 0.5f);
            if (cov > 0) blend(x, y, c, (int)(cov * a));
        }
    }
}

void Canvas::glow(float cx, float cy, float rad, Color c, int strength, float squash) {
    if (rad < 1) return;
    int cr = (c >> 11) & 31, cg = (c >> 5) & 63, cb = c & 31;
    float inv = 1.0f / (rad * rad), sq = 1.0f / (squash * squash), ry = rad * squash;
    for (int y = imax(clip.y, (int)(cy - ry)); y <= imin(clip.bottom() - 1, (int)(cy + ry)); y++)
        for (int x = imax(clip.x, (int)(cx - rad)); x <= imin(clip.right() - 1, (int)(cx + rad)); x++) {
            float f = 1.0f - ((x - cx) * (x - cx) + (y - cy) * (y - cy) * sq) * inv;
            if (f <= 0) continue;
            int k = (int)(f * f * strength);
            Color* p = px + y * w + x;
            int r = ((*p >> 11) & 31) + (cr * k >> 8), g = ((*p >> 5) & 63) + (cg * k >> 8), b = (*p & 31) + (cb * k >> 8);
            *p = (Color)((imin(r, 31) << 11) | (imin(g, 63) << 5) | imin(b, 31));
        }
}

void Canvas::alphaMap(int x, int y, int mw, int mh, const uint8_t* a4, Color c, int a) {
    int stride = (mw + 1) / 2;
    for (int j = 0; j < mh; j++) {
        int yy = y + j;
        if (yy < clip.y || yy >= clip.bottom()) continue;
        const uint8_t* row = a4 + j * stride;
        for (int i = 0; i < mw; i++) {
            int xx = x + i;
            if (xx < clip.x || xx >= clip.right()) continue;
            int v = (i & 1) ? (row[i >> 1] & 15) : (row[i >> 1] >> 4);
            if (v) { Color* p = px + yy * w + xx; *p = mix(*p, c, v * 17 * a / 255); }
        }
    }
}

uint32_t utf8Next(const char*& s) {
    uint8_t c = (uint8_t)*s;
    if (!c) return 0;
    s++;
    if (c < 0x80) return c;
    int n; uint32_t v;
    if ((c & 0xE0) == 0xC0) { n = 1; v = c & 0x1F; }
    else if ((c & 0xF0) == 0xE0) { n = 2; v = c & 0x0F; }
    else if ((c & 0xF8) == 0xF0) { n = 3; v = c & 0x07; }
    else return '?';
    while (n-- && ((uint8_t)*s & 0xC0) == 0x80) v = (v << 6) | ((uint8_t)*s++ & 0x3F);
    return v;
}

static const Glyph* findGlyph(const Font& f, uint32_t code) {
    int lo = 0, hi = f.count - 1;
    while (lo <= hi) {
        int mid = (lo + hi) / 2;
        if (f.glyphs[mid].code == code) return &f.glyphs[mid];
        if (f.glyphs[mid].code < code) lo = mid + 1; else hi = mid - 1;
    }
    return nullptr;
}

int textWidth(const char* s, const Font& f) {
    int total = 0;
    while (uint32_t c = utf8Next(s)) {
        const Glyph* g = findGlyph(f, c);
        if (g) total += g->adv;
    }
    return total;
}

int Canvas::text(int x, int y, const char* s, const Font& f, Color c, Align al) {
    int width = textWidth(s, f);
    if (al == CENTER) x -= width / 2;
    else if (al == RIGHT) x -= width;
    int top = y - f.capTop;
    while (uint32_t code = utf8Next(s)) {
        const Glyph* g = findGlyph(f, code);
        if (!g) continue;
        if (g->w) alphaMap(x + g->xo, top + g->yo, g->w, g->h, f.bits + g->off, c);
        x += g->adv;
    }
    return width;
}

void Canvas::textFit(int x, int y, int maxW, const char* s, const Font& f, Color c, Align al) {
    if (textWidth(s, f) <= maxW) { text(x, y, s, f, c, al); return; }
    char buf[160];
    int dots = textWidth("…", f);
    const char* p = s;
    size_t len = 0;
    int width = 0;
    while (*p) {
        const char* start = p;
        uint32_t code = utf8Next(p);
        const Glyph* g = findGlyph(f, code);
        int adv = g ? g->adv : 0;
        if (width + adv + dots > maxW || len + (size_t)(p - start) + 4 >= sizeof(buf)) break;
        memcpy(buf + len, start, p - start);
        len += p - start;
        width += adv;
    }
    memcpy(buf + len, "…", 4);
    text(x, y, buf, f, c, al);
}
