#include "car3d.h"
#include "../assets/car_mesh.h"
#include <math.h>
#include <new>
#include <string.h>

namespace {

constexpr float D2R = 0.0174532925f;
enum { PAINT, GLASS, TIRE, RIM, BLACK, HEAD, TAIL, FOG, CHROME, INTERIOR, NMAT };

struct V3 { float x, y, z; };
inline V3 operator-(V3 a, V3 b) { return {a.x - b.x, a.y - b.y, a.z - b.z}; }
inline V3 operator+(V3 a, V3 b) { return {a.x + b.x, a.y + b.y, a.z + b.z}; }
inline V3 operator*(V3 a, float s) { return {a.x * s, a.y * s, a.z * s}; }
inline float dot(V3 a, V3 b) { return a.x * b.x + a.y * b.y + a.z * b.z; }
inline V3 cross(V3 a, V3 b) { return {a.y * b.z - a.z * b.y, a.z * b.x - a.x * b.z, a.x * b.y - a.y * b.x}; }
// racine inverse approchée : le FPU de l'ESP32-S3 n'a ni division ni racine rapides
inline float rsqrt(float x) {
    union { float f; uint32_t i; } u = {x};
    u.i = 0x5f3759df - (u.i >> 1);
    u.f *= 1.5f - 0.5f * x * u.f * u.f;
    return u.f;
}
inline V3 normalize(V3 a) { float l = dot(a, a); return l > 1e-12f ? a * rsqrt(l) : a; }

// Charnière : axe vertical (portes) ou transversal (capot, hayon)
struct Hinge { bool vertical; float x, y, z, maxDeg; };
const Hinge HINGES[7] = {
    {true, 0, 0, 0, 0},
    {true, -0.99f, 1.10f, 0, -56},   // AVG
    {true, 0.99f, 1.10f, 0, 56},     // AVD
    {true, -0.99f, -0.18f, 0, -56},  // ARG
    {true, 0.99f, -0.18f, 0, 56},    // ARD
    {false, 0, 1.11f, 1.10f, 40},    // capot
    {false, 0, -1.40f, 1.63f, -50},  // hayon
};

struct Xform { float s, c; bool active; };

inline void rotatePart(const Hinge& h, const Xform& t, V3& p, V3& n) {
    if (h.vertical) {
        float dx = p.x - h.x, dy = p.y - h.y;
        p.x = h.x + dx * t.c - dy * t.s;  p.y = h.y + dx * t.s + dy * t.c;
        float nx = n.x, ny = n.y;
        n.x = nx * t.c - ny * t.s;  n.y = nx * t.s + ny * t.c;
    } else {
        float dy = p.y - h.y, dz = p.z - h.z;
        p.y = h.y + dy * t.c - dz * t.s;  p.z = h.z + dy * t.s + dz * t.c;
        float ny = n.y, nz = n.z;
        n.y = ny * t.c - nz * t.s;  n.z = ny * t.s + nz * t.c;
    }
}

// Sommets des roues (numéro de roue, ou -1) : elles sont isolées de la carrosserie dans le maillage,
// on les reconnaît à leur position pour les faire tourner autour de leur axe
struct WheelMap {
    int8_t of[CAR_NVERT];
    WheelMap() {
        for (int i = 0; i < CAR_NVERT; i++) {
            of[i] = -1;
            for (int w = 0; w < 4; w++) {
                const float* c = CAR_WHEELS[w];
                float dy = CAR_VERT[i].y * 0.001f - c[1], dz = CAR_VERT[i].z * 0.001f - c[2], r = c[3] + 0.0015f;
                if (fabsf(CAR_VERT[i].x * 0.001f - c[0]) <= c[4] * 0.52f + 0.0015f && dy * dy + dz * dz <= r * r) of[i] = w;
            }
        }
    }
};
const WheelMap WHEEL_MAP;

// brillance par matière ; la couleur est portée par chaque triangle
const uint8_t SPEC[NMAT] = {255, 235, 30, 220, 60, 255, 200, 200, 255, 10};

struct View {
    V3 eye, right, up, fwd;
    float f, cx, cy;
    bool project(V3 p, float& sx, float& sy, float& iz) const {
        V3 d = p - eye;
        float z = dot(d, fwd);
        if (z < 0.3f) return false;
        iz = 1.0f / z;
        sx = cx + f * dot(d, right) * iz;
        sy = cy - f * dot(d, up) * iz;
        return true;
    }
};

// Orientation et position de la caméra (la focale et le centre dépendent de la zone et de l'échelle)
View makeView(const Rect&, const Camera& cam) {
    View v;
    float yaw = cam.yaw * D2R, pitch = cam.pitch * D2R;
    V3 target = {0, 0, 0.82f};
    V3 back = {sinf(yaw) * cosf(pitch), -cosf(yaw) * cosf(pitch), sinf(pitch)};
    v.eye = target + back * cam.dist;
    v.fwd = back * -1.0f;
    v.right = {cosf(yaw), sinf(yaw), 0};
    v.up = cross(v.right, v.fwd);
    return v;
}

// Remplissage d'un polygone convexe projeté (sol : ombre, faisceaux)
void fillPoly(Canvas& c, const float* xs, const float* ys, int n, Color col, int alpha) {
    float lo = 1e9f, hi = -1e9f;
    for (int i = 0; i < n; i++) { if (ys[i] < lo) lo = ys[i]; if (ys[i] > hi) hi = ys[i]; }
    int y0 = (int)lo, y1 = (int)hi + 1;
    if (y0 < c.clip.y) y0 = c.clip.y;
    if (y1 > c.clip.bottom()) y1 = c.clip.bottom();
    for (int y = y0; y < y1; y++) {
        float yy = y + 0.5f, mn = 1e9f, mx = -1e9f;
        for (int i = 0; i < n; i++) {
            int j = (i + 1) % n;
            if ((ys[i] <= yy) != (ys[j] <= yy)) {
                float x = xs[i] + (yy - ys[i]) * (xs[j] - xs[i]) / (ys[j] - ys[i]);
                if (x < mn) mn = x;
                if (x > mx) mx = x;
            }
        }
        if (mx > mn) c.fillAlpha(Rect((int)(mn + 0.5f), y, (int)(mx - mn + 0.5f), 1), col, alpha);
    }
}

// Décor au sol et halos : projetés une fois par image, puis dessinés bande par bande
struct Ground { float xs[32], ys[32]; uint8_t n, alpha; Color col; };
struct Glow { float x, y, r, squash; Color col; uint8_t strength; };

struct Scene {
    Ground poly[40];
    Glow beam[16], halo[20];
    int npoly = 0, nbeam = 0, nhalo = 0;

    void ground(const View& v, const V3* p, int n, Color col, int alpha) {
        if (npoly >= 40) return;
        Ground& g = poly[npoly];
        float iz;
        for (int i = 0; i < n; i++)
            if (!v.project(p[i], g.xs[i], g.ys[i], iz)) return;
        g.n = n;
        g.col = col;
        g.alpha = alpha;
        npoly++;
    }
    // dessine dans une bande dont l'origine écran est (ox, oy)
    void drawGround(Canvas& c, float ox, float oy) const {
        for (int k = 0; k < npoly; k++) {
            const Ground& g = poly[k];
            float xs[32], ys[32];
            for (int i = 0; i < g.n; i++) { xs[i] = g.xs[i] - ox; ys[i] = g.ys[i] - oy; }
            fillPoly(c, xs, ys, g.n, g.col, g.alpha);
        }
        for (int i = 0; i < nbeam; i++) draw(c, beam[i], ox, oy);
    }
    void drawHalos(Canvas& c, float ox, float oy) const {
        for (int i = 0; i < nhalo; i++) draw(c, halo[i], ox, oy);
    }
    static void draw(Canvas& c, const Glow& g, float ox, float oy) {
        if (g.y - oy + g.r * g.squash < 0 || g.y - oy - g.r * g.squash >= c.h) return;
        c.glow(g.x - ox, g.y - oy, g.r, g.col, g.strength, g.squash);
    }
};

void ellipse3(V3* out, int n, float rx, float ry) {
    for (int i = 0; i < n; i++) {
        float a = i * 6.2831853f / n;
        out[i] = {cosf(a) * rx, sinf(a) * ry, 0};
    }
}

struct Corner { float x, y, z, r, g, b; };

inline float clamp255(float v) { return v < 0 ? 0 : (v > 254 ? 254 : v); }

// Triangle gouraud avec z-buffer dans une bande [0,w)x[0,h)
__attribute__((optimize("O2"))) void rasterTri(uint16_t* col, uint16_t* zb, int w, int h,
                                               const Corner& a, const Corner& b, const Corner& c) {
    float area = (b.x - a.x) * (c.y - a.y) - (c.x - a.x) * (b.y - a.y);
    if (fabsf(area) < 0.01f) return;
    const Corner *v0 = &a, *v1 = &b, *v2 = &c;
    if (v1->y < v0->y) { const Corner* t = v0; v0 = v1; v1 = t; }
    if (v2->y < v0->y) { const Corner* t = v0; v0 = v2; v2 = t; }
    if (v2->y < v1->y) { const Corner* t = v1; v1 = v2; v2 = t; }
    int y0 = (int)(v0->y + 0.5f), y1 = (int)(v2->y + 0.5f);
    if (y0 < 0) y0 = 0;
    if (y1 > h) y1 = h;
    if (y1 <= y0) return;                 // aucun centre de ligne couvert : rien à préparer
    float ia = 1.0f / area;
#define GRAD(F, DX, DY)                                                     \
    float DX = ((b.F - a.F) * (c.y - a.y) - (c.F - a.F) * (b.y - a.y)) * ia; \
    float DY = ((c.F - a.F) * (b.x - a.x) - (b.F - a.F) * (c.x - a.x)) * ia;
    GRAD(z, zx, zy) GRAD(r, rx, ry) GRAD(g, gx, gy) GRAD(b, bx, by)
#undef GRAD
    float s02 = (v2->x - v0->x) / (v2->y - v0->y);
    float s01 = v1->y - v0->y > 1e-5f ? (v1->x - v0->x) / (v1->y - v0->y) : 0;
    float s12 = v2->y - v1->y > 1e-5f ? (v2->x - v1->x) / (v2->y - v1->y) : 0;
    int32_t dz = (int32_t)(zx * 65536.0f), dr = (int32_t)(rx * 65536.0f), dg = (int32_t)(gx * 65536.0f), db = (int32_t)(bx * 65536.0f);
    for (int y = y0; y < y1; y++) {
        float yy = y + 0.5f;
        float xa = v0->x + s02 * (yy - v0->y);
        float xb = yy < v1->y ? v0->x + s01 * (yy - v0->y) : v1->x + s12 * (yy - v1->y);
        if (xa > xb) { float t = xa; xa = xb; xb = t; }
        int x0 = (int)(xa + 0.5f), x1 = (int)(xb + 0.5f);
        if (x0 < 0) x0 = 0;
        if (x1 > w) x1 = w;
        if (x1 <= x0) continue;
        float dx = x0 + 0.5f - a.x, dy = yy - a.y;
        int32_t iz = (int32_t)((a.z + zx * dx + zy * dy) * 65536.0f);
        int32_t r = (int32_t)(clamp255(a.r + rx * dx + ry * dy) * 65536.0f);
        int32_t g = (int32_t)(clamp255(a.g + gx * dx + gy * dy) * 65536.0f);
        int32_t bl = (int32_t)(clamp255(a.b + bx * dx + by * dy) * 65536.0f);
        uint16_t* pz = zb + y * w + x0;
        uint16_t* pc = col + y * w + x0;
        for (int x = x0; x < x1; x++, pz++, pc++, iz += dz, r += dr, g += dg, bl += db) {
            uint16_t d = (uint16_t)(iz >> 16);
            if (d > *pz) {
                *pz = d;
                int R = r >> 16, G = g >> 16, B = bl >> 16;
                if ((unsigned)R > 255) R = R < 0 ? 0 : 255;
                if ((unsigned)G > 255) G = G < 0 ? 0 : 255;
                if ((unsigned)B > 255) B = B < 0 ? 0 : 255;
                *pc = rgb(R, G, B);
            }
        }
    }
}

// Lisse les contours de la voiture sur le fond (là où la profondeur passe à zéro)
__attribute__((optimize("O2"))) void smoothEdges(uint16_t* col, const uint16_t* zb, int w, int h) {
    for (int y = 0; y < h - 1; y++) {
        uint16_t* c = col + y * w;
        const uint16_t* z = zb + y * w;
        for (int x = 0; x < w - 1; x++) {
            bool in = z[x] != 0;
            if (in != (z[x + 1] != 0)) {
                if (in) c[x + 1] = mix(c[x + 1], c[x], 96);
                else c[x] = mix(c[x], c[x + 1], 96);
            }
            if (in != (z[x + w] != 0)) {
                if (in) c[x + w] = mix(c[x + w], c[x], 96);
                else c[x] = mix(c[x], c[x + w], 96);
            }
        }
    }
}

}  // namespace

// Triangle prêt à dessiner : coordonnées écran en 1/16 de pixel
struct TriRec { int16_t x[3], y[3]; uint16_t z[3], c[3]; };
static const int MAX_BANDS = 128;

struct CarRenderer::Frame {
    Scene sc;
    Canvas* dst;
    const Color* background;
    Rect area;                  // zone écran
    int w, h, scale;            // taille calculée (écran / scale)
    int ox, oy;                 // coin du rectangle calculé dans la zone (repère réduit)
    int rows, bands;
    View v;
    Xform xf[7];
    Xform wheel;
    uint32_t start[MAX_BANDS + 1];
};

size_t CarRenderer::workSize() {
    return sizeof(PV) * CAR_NVERT + sizeof(TriRec) * CAR_NTRI + sizeof(uint16_t) * 2 * CAR_NTRI + sizeof(uint16_t) * LIST_MAX + sizeof(Frame);
}

void CarRenderer::init(void* scratch0, void* scratch1, size_t scratchPixels, void* work) {
    scratch[0] = (uint16_t*)scratch0;
    scratch[1] = (uint16_t*)scratch1;
    bandPx = scratchPixels;
    uint8_t* w = (uint8_t*)work;
    pv = (PV*)w;                w += sizeof(PV) * CAR_NVERT;
    recs = (TriRec*)w;          w += sizeof(TriRec) * CAR_NTRI;
    span = (uint16_t*)w;        w += sizeof(uint16_t) * 2 * CAR_NTRI;
    list = (uint16_t*)w;        w += sizeof(uint16_t) * LIST_MAX;
    frame = new (w) Frame();
}

// Dessine les bandes first, first+step, ... avec le tampon du cœur « lane »
void CarRenderer::drawBands(int first, int step, int lane) {
    Frame& f = *frame;
    int bw = f.w;
    uint16_t line[1026];
    uint16_t* band = scratch[lane];
    uint16_t* zband = band + bandPx;
    for (int bi = first; bi < f.bands; bi += step) {
        int top = bi * f.rows;
        int h = f.rows;
        if (top + h > f.h) h = f.h - top;
        // fond : dégradé vertical, deux pixels lus par ligne puis répétés (évite de relire la PSRAM)
        for (int y = 0; y < h; y++) {
            const uint16_t* src = f.background + (f.area.y + (f.oy + top + y) * f.scale) * f.dst->w + f.area.x + f.ox * f.scale;
            uint32_t pair = src[0] | ((uint32_t)src[1] << 16);
            uint16_t* d = band + y * bw;
            int x = 0;
            for (; x + 1 < bw; x += 2) memcpy(d + x, &pair, 4);
            if (x < bw) d[x] = (uint16_t)pair;
        }
        Canvas bc(band, bw, h);
        f.sc.drawGround(bc, f.ox, f.oy + top);
        memset(zband, 0, (size_t)bw * h * 2);
        for (uint32_t i = f.start[bi]; i < f.start[bi + 1]; i++) {
            const TriRec& t = recs[list[i]];
            Corner q[3];
            for (int k = 0; k < 3; k++) {
                q[k].x = t.x[k] * 0.0625f - f.ox;
                q[k].y = t.y[k] * 0.0625f - f.oy - top;
                q[k].z = t.z[k];
                q[k].r = (t.c[k] >> 11) * 8.25f;
                q[k].g = ((t.c[k] >> 5) & 63) * 4.05f;
                q[k].b = (t.c[k] & 31) * 8.25f;
            }
            rasterTri(band, zband, bw, h, q[0], q[1], q[2]);
        }
        if (f.scale == 1) smoothEdges(band, zband, bw, h);
        if (f.scale == 1 && mask)
            for (int y = 0; y < h; y++) {
                uint8_t* m = mask + (f.oy + top + y) * f.area.w + f.ox;
                for (int x = 0; x < bw; x++) m[x] = zband[y * bw + x] != 0;
            }
        f.sc.drawHalos(bc, f.ox, f.oy + top);
        for (int y = 0; y < h; y++) {
            uint16_t* d = f.dst->px + (f.area.y + (f.oy + top + y) * f.scale) * f.dst->w + f.area.x + f.ox * f.scale;
            if (f.scale == 1) {
                memcpy(d, band + y * bw, bw * 2);
            } else {
                const uint16_t* s = band + y * bw;
                for (int x = 0; x < bw; x++) {
                    uint32_t pair = s[x] * 0x10001u;
                    memcpy(line + 2 * x, &pair, 4);
                }
                memcpy(d, line, bw * 4);
                memcpy(d + f.dst->w, line, bw * 4);
            }
        }
    }
}

void CarRenderer::lanes(int first, int step) { drawBands(first, step, first); }

// Transforme et éclaire un sommet sur « step » à partir de « first »
void CarRenderer::transform(int first, int step) {
    const View& v = frame->v;
    const Xform* xf = frame->xf;
    const V3 key = normalize({-0.45f, 0.55f, 0.70f});
    const V3 fill = normalize({0.80f, -0.30f, 0.35f});
    for (int i = first; i < CAR_NVERT; i += step) {
        const MeshVert& m = CAR_VERT[i];
        V3 p = {m.x * 0.001f, m.y * 0.001f, m.z * 0.001f};
        V3 n = {m.nx / 127.0f, m.ny / 127.0f, m.nz / 127.0f};
        if (m.part && xf[m.part].active) rotatePart(HINGES[m.part], xf[m.part], p, n);
        if (frame->wheel.active && WHEEL_MAP.of[i] >= 0) {
            const float* c = CAR_WHEELS[WHEEL_MAP.of[i]];
            rotatePart({false, 0, c[1], c[2], 0}, frame->wheel, p, n);
        }
        PV& o = pv[i];
        float sx, sy, iz;
        if (!v.project(p, sx, sy, iz) || fabsf(sx) > 2000 || fabsf(sy) > 2000) { o.iz = 0; continue; }
        o.sx = (int16_t)(sx * 16);
        o.sy = (int16_t)(sy * 16);
        float zz = iz * 100000.0f;             // 1/z : plus grand = plus proche
        o.iz = zz > 65000 ? 65000 : (uint16_t)zz;
        V3 e = normalize(v.eye - p);
        float ne = dot(n, e);
        if (ne < 0) { n = n * -1.0f; ne = -ne; }
        float k = dot(n, key), fl = dot(n, fill);
        float diff = 0.30f + 0.10f * n.z + 0.50f * (k > 0 ? k : 0) + 0.22f * (fl > 0 ? fl : 0);
        // reflet : spot principal + « boîte à lumière » horizontale du studio
        V3 r = n * (2 * ne) - e;
        V3 half = normalize(key + e);
        float s = dot(n, half);
        s = s > 0 ? s * s : 0;
        s *= s; s *= s; s *= s;                       // ^16
        float strip = 1.0f - fabsf(r.z - 0.34f) * 4.2f;
        float spec = 0.55f * s + (strip > 0 ? 0.40f * strip * strip : 0) + (r.z > 0.75f ? (r.z - 0.75f) * 0.9f : 0);
        float edge = 1.0f - ne;
        spec += 0.22f * edge * edge * edge;
        o.diff = (uint8_t)(diff > 1.4f ? 255 : diff * 182);
        o.spec = (uint8_t)(spec > 1 ? 255 : spec * 255);
    }
}

void CarRenderer::wheel(int i, float& x, float& y, float& z, float& radius, float& width) {
    const float* w = CAR_WHEELS[i];
    x = w[0]; y = w[1]; z = w[2]; radius = w[3]; width = w[4];
}

bool CarRenderer::project(const Rect& view, const Camera& cam, float x, float y, float z, float& sx, float& sy) {
    View v = makeView(view, cam);
    float fit = view.w < view.h * 1.55f ? view.w : view.h * 1.55f, iz;
    v.f = fit * 1.62f;
    v.cx = view.x + view.w * 0.5f;
    v.cy = view.y + view.h * 0.52f;
    return v.project({x, y, z}, sx, sy, iz);
}

void CarRenderer::render(Canvas& dst, const Rect& view, const CarPose& pose, const Camera& cam,
                         const Color* background, Color accent, int scale, Rect* drawn) {
    if (!frame || !scratch[0]) return;
    Rect oldClip = dst.clip;
    dst.setClip(view);
    Rect area = dst.clip;
    dst.clip = oldClip;
    if (only) {
        int x0 = only->x > area.x ? only->x : area.x, y0 = only->y > area.y ? only->y : area.y;
        int x1 = only->right() < area.right() ? only->right() : area.right();
        int y1 = only->bottom() < area.bottom() ? only->bottom() : area.bottom();
        area = Rect(x0, y0, x1 - x0, y1 - y0);
    }
    scale = scale == 2 ? 2 : 1;
    int bw = area.w / scale, bh = area.h / scale;
    if (bw <= 1 || bh <= 0) return;
    if (bandPx / bw < 2 || (bh + (int)(bandPx / bw) - 1) / (int)(bandPx / bw) > MAX_BANDS) return;

    // ---- caméra ----
    View v = makeView(view, cam);
    // tout est calculé dans le repère de la zone, à l'échelle demandée
    const Rect& ref = frameAs ? *frameAs : view;
    float fit = ref.w < ref.h * 1.55f ? ref.w : ref.h * 1.55f;
    v.f = fit * 1.62f / scale;
    v.cx = (ref.x - area.x + ref.w * 0.5f) / scale;
    v.cy = (ref.y - area.y + ref.h * 0.52f) / scale;

    // ---- décor ----
    Scene& sc = frame->sc;
    sc.npoly = sc.nbeam = sc.nhalo = 0;
    V3 ring[32];
    bool ground = pose.parts & CarPose::GROUND, body = pose.parts & CarPose::CAR;
    if (ground && pose.stand) {   // plateau tournant
        ellipse3(ring, 32, 3.55f, 3.55f);
        sc.ground(v, ring, 32, accent, 20);
        ellipse3(ring, 32, 3.48f, 3.48f);
        sc.ground(v, ring, 32, rgb(10, 13, 19), 255);
    }
    // faisceaux : taches de lumière diffuses posées sur le sol
    if (ground && (pose.low || pose.high || pose.fogF)) {
        int steps = pose.high ? 8 : (pose.low ? 6 : 4);
        Color lc = pose.low || pose.high ? rgb(185, 205, 255) : rgb(255, 225, 170);
        float squash = sinf(cam.pitch * D2R) * 0.9f + 0.12f;
        for (int side = -1; side <= 1; side += 2)
            for (int k = 0; k < steps; k++) {
                float sx, sy, iz;
                V3 p = {side * (0.65f + k * 0.07f), 3.0f + k * 0.48f, 0};
                if (sc.nbeam < 16 && v.project(p, sx, sy, iz))
                    sc.beam[sc.nbeam++] = {sx, sy, (0.62f + k * 0.11f) * v.f * iz, squash, lc, (uint8_t)(46 - k * 4)};
            }
    }
    // route : deux lignes en pointillés qui défilent (mêmes mesures que l'écran, Ui::drawRoad)
    if (ground && pose.road > 0.01f) {
        const float PERIOD = 2.4f, LEN = 1.2f, HALF = 0.05f;
        for (int side = -1; side <= 1; side += 2)
            for (float y = -7.2f - pose.roadPos; y < 6.5f; y += PERIOD) {
                float fade = 1.0f - fabsf(y + LEN / 2) / 7.0f;
                if (fade <= 0.05f) continue;
                float alpha = fade * 330;
                if (alpha > 230) alpha = 230;
                V3 d[4] = {{side * 1.75f - HALF, y, 0}, {side * 1.75f + HALF, y, 0},
                           {side * 1.75f + HALF, y + LEN, 0}, {side * 1.75f - HALF, y + LEN, 0}};
                sc.ground(v, d, 4, rgb(128, 142, 164), (int)(alpha * pose.road));
            }
    }
    if (ground) {
    auto pool = [&](float y, float rx, float ry, Color c, int a) {
        V3 e[16];
        ellipse3(e, 16, rx, ry);
        for (int i = 0; i < 16; i++) e[i].y += y;
        sc.ground(v, e, 16, c, a);
    };
    if (pose.reverse) pool(-3.4f, 1.3f, 1.0f, rgb(255, 255, 255), 34);
    if (pose.pos || pose.low) pool(-3.0f, 1.2f, 0.6f, rgb(255, 20, 20), 18);     // pas au freinage : les zones des feux restent petites
    // ombre portée, en couches pour l'adoucir
    for (int k = 0; k < 4; k++) {
        float g = 1.18f - k * 0.09f;
        ellipse3(ring, 24, 1.05f * g, 2.75f * g);
        sc.ground(v, ring, 24, 0, 48);
    }
    }

    // ---- sommets (répartis sur les deux cœurs) ----
    for (int p = 0; p < 7; p++) {
        float o = p ? pose.open[p - 1] : 0;
        float a = HINGES[p].maxDeg * o * D2R;
        frame->xf[p] = {sinf(a), cosf(a), o > 0.001f};
    }
    frame->wheel = {sinf(pose.wheelAngle), cosf(pose.wheelAngle), pose.wheelAngle != 0};
    frame->v = v;
    if (!body) {}                 // sol seul : rien à transformer
    else if (parallel && scratch[1]) parallel(this, &CarRenderer::transform);
    else transform(0, 1);

    bool headOn = pose.low || pose.high, tailOn = pose.pos || pose.low || pose.high;
    // ---- halos ----
    auto halo = [&](float x, float y, float z, float ny, float radius, Color c, int strength) {
        float sx, sy, iz;
        V3 p = {x, y, z};
        if (!body || !v.project(p, sx, sy, iz)) return;
        V3 n = normalize({x > 0 ? 0.45f : -0.45f, ny, 0.1f});
        float facing = dot(n, normalize(v.eye - p));
        if (facing <= 0.05f) return;
        float k = facing > 0.6f ? 1.0f : facing / 0.6f;
        if (sc.nhalo < 20) sc.halo[sc.nhalo++] = {sx, sy, radius * v.f * iz, 1.0f, c, (uint8_t)(strength * k)};
    };
    for (int side = -1; side <= 1; side += 2) {
        float x = side * 0.70f;
        if (headOn) halo(x, 2.46f, 0.75f, 1, pose.high ? 0.66f : 0.46f, rgb(190, 215, 255), 200);
        else if (pose.pos) halo(x, 2.46f, 0.75f, 1, 0.20f, rgb(220, 230, 255), 130);
        if (pose.fogF) halo(side * 0.73f, 2.54f, 0.37f, 1, 0.34f, rgb(255, 236, 190), 220);
        if (pose.brake) halo(side * 0.78f, -2.60f, 1.00f, -1, 0.50f, rgb(255, 20, 10), 130);
        else if (tailOn) halo(side * 0.78f, -2.60f, 1.00f, -1, 0.26f, rgb(255, 20, 10), 80);
        if (pose.reverse) halo(side * 0.46f, -2.70f, 1.00f, -1, 0.36f, rgb(235, 245, 255), 170);
        if (pose.fogR && side < 0) halo(side * 0.45f, -2.70f, 0.55f, -1, 0.45f, rgb(255, 30, 20), 240);
        bool turn = side < 0 ? pose.turnL : pose.turnR;
        if (turn) {
            halo(side * 0.86f, 2.26f, 0.75f, 1, 0.42f, rgb(255, 150, 0), 235);
            halo(side * 0.86f, -2.52f, 1.00f, -1, 0.42f, rgb(255, 150, 0), 235);
            halo(side * 1.14f, 1.00f, 1.20f, 0.4f, 0.24f, rgb(255, 150, 0), 220);
        }
    }
    // ---- cadrage : rectangle réellement occupé (voiture, ombre, halos) ----
    int bx0 = 100000, by0 = 100000, bx1 = -100000, by1 = -100000;
    auto grow = [&](float x0, float y0, float x1, float y1) {
        if (x0 < bx0) bx0 = (int)x0;
        if (y0 < by0) by0 = (int)y0;
        if (x1 > bx1) bx1 = (int)x1 + 1;
        if (y1 > by1) by1 = (int)y1 + 1;
    };
    {
        int xa = 32000, ya = 32000, xb = -32000, yb = -32000;
        for (int i = 0; body && i < CAR_NVERT; i++) {
            const PV& p = pv[i];
            if (!p.iz) continue;
            if (p.sx < xa) xa = p.sx;
            if (p.sx > xb) xb = p.sx;
            if (p.sy < ya) ya = p.sy;
            if (p.sy > yb) yb = p.sy;
        }
        if (xb >= xa) grow(xa / 16.0f - 1, ya / 16.0f - 1, xb / 16.0f + 1, yb / 16.0f + 1);
    }
    for (int k = 0; k < sc.npoly; k++)
        for (int i = 0; i < sc.poly[k].n; i++) grow(sc.poly[k].xs[i], sc.poly[k].ys[i], sc.poly[k].xs[i], sc.poly[k].ys[i]);
    for (int i = 0; i < sc.nbeam; i++) { const Glow& g = sc.beam[i]; grow(g.x - g.r, g.y - g.r * g.squash, g.x + g.r, g.y + g.r * g.squash); }
    for (int i = 0; i < sc.nhalo; i++) { const Glow& g = sc.halo[i]; grow(g.x - g.r, g.y - g.r, g.x + g.r, g.y + g.r); }
    // union avec ce que ce tampon d'écran contenait déjà
    if (drawn && drawn->w > 0) {
        grow((drawn->x - area.x) / (float)scale, (drawn->y - area.y) / (float)scale,
             (drawn->right() - area.x) / (float)scale, (drawn->bottom() - area.y) / (float)scale);
    }
    if (bx0 < 0) bx0 = 0;
    if (by0 < 0) by0 = 0;
    bx0 &= ~1;
    bx1 = (bx1 + 1) & ~1;
    if (bx1 > bw) bx1 = bw;
    if (by1 > bh) by1 = bh;
    if (bx1 - bx0 < 2 || by1 - by0 < 1) return;
    if (drawn) *drawn = Rect(area.x + bx0 * scale, area.y + by0 * scale, (bx1 - bx0) * scale, (by1 - by0) * scale);
    int ox = bx0, oy = by0;
    bw = bx1 - bx0;
    bh = by1 - by0;
    int rows = (int)(bandPx / bw);
    if ((bh + rows - 1) / rows > MAX_BANDS) return;

    // ---- triangles : un seul passage, puis rangement par bande ----
    bool anyOpen = false;
    for (float o : pose.open) anyOpen |= o > 0.001f;
    int bands = (bh + rows - 1) / rows;
    uint32_t count[MAX_BANDS] = {0};
    int n = 0;
    uint32_t entries = 0;
    int areaTop = oy * 16, areaBottom = (oy + bh) * 16;

    for (int i = 0; body && i < CAR_NTRI; i++) {
        const MeshTri& t = CAR_TRI[i];
        const PV a = pv[t.a], b = pv[t.b], c = pv[t.c];
        if (!a.iz || !b.iz || !c.iz) continue;
        // tout fermé : ni habitacle ni faces arrière à dessiner
        bool backface = (int32_t)(b.sx - a.sx) * (c.sy - a.sy) - (int32_t)(c.sx - a.sx) * (b.sy - a.sy) > 0;
        if (!anyOpen && (t.mat == INTERIOR || (backface && (t.mat == PAINT || t.mat == GLASS)))) continue;
        int lo = a.sy < b.sy ? a.sy : b.sy, hi = a.sy > b.sy ? a.sy : b.sy;
        if (c.sy < lo) lo = c.sy;
        if (c.sy > hi) hi = c.sy;
        if (hi < areaTop || lo >= areaBottom) continue;
        // aucun centre de pixel couvert verticalement : invisible
        if (((lo + 7) >> 4) == ((hi + 7) >> 4)) continue;

        // couleur propre du triangle (RGB565)
        float cr = (t.color >> 11) * 8.22f, cg = ((t.color >> 5) & 63) * 4.05f, cb = (t.color & 31) * 8.22f;
        bool inner = backface && t.part != 0 && (t.mat == PAINT || t.mat == GLASS);
        int emit = 0;  // 0 non, 1 blanc, 2 rouge, 3 ambre
        float level = 1;
        if (t.mat == HEAD) {
            float mx = (CAR_VERT[t.a].x + CAR_VERT[t.b].x + CAR_VERT[t.c].x) / 3000.0f;
            if ((pose.turnL && mx < -0.72f) || (pose.turnR && mx > 0.72f)) emit = 3;
            else if (headOn) emit = 1;
            else if (pose.pos) { emit = 1; level = 0.78f; }
        } else if (t.mat == TAIL) {
            // feux en deux blocs : verre rouge, et pastille claire (clignotant à l'extérieur, recul à l'intérieur)
            float mx = (CAR_VERT[t.a].x + CAR_VERT[t.b].x + CAR_VERT[t.c].x) / 3000.0f;
            bool clear = cg > cr * 0.55f;
            bool outer = fabsf(mx) > 0.62f;
            bool turn = (pose.turnL && mx < 0) || (pose.turnR && mx > 0);
            if (clear) {
                if (turn && outer) emit = 3;
                else if (pose.reverse && !outer) emit = 1;
            } else if (pose.brake) emit = 2;
            else if (tailOn) { emit = 2; level = 0.70f; }
        } else if (t.mat == FOG && pose.fogF) emit = 1;

        const PV* p[3] = {&a, &b, &c};
        TriRec& r = recs[n];
        for (int k = 0; k < 3; k++) {
            r.x[k] = p[k]->sx;
            r.y[k] = p[k]->sy;
            r.z[k] = p[k]->iz;
            float R, G, B;
            if (emit) {
                float lum = level * (0.80f + p[k]->diff * 0.001f);
                R = (emit == 1 ? 250 : 255) * lum;
                G = (emit == 1 ? 252 : (emit == 2 ? 34 : 164)) * lum;
                B = (emit == 1 ? 255 : (emit == 2 ? 30 : 0)) * lum;
            } else if (inner) {
                float d = p[k]->diff * (1.0f / 255);
                R = 62 * d; G = 64 * d; B = 72 * d;
            } else {
                // les optiques gardent leur couleur de texture, presque sans ombrage
                bool lamp = t.mat == HEAD || t.mat == TAIL;
                float d = lamp ? 0.55f + p[k]->diff * 0.0025f : p[k]->diff * (1.0f / 182);
                float sp = p[k]->spec * SPEC[t.mat] * (1.0f / 255) * (t.mat == GLASS ? 0.55f : (lamp ? 0.25f : 0.62f));
                // peinture métallisée : reflet large et neutre sur la teinte sombre
                if (t.mat == PAINT) sp = sp * 0.75f + (d > 0.8f ? (d - 0.8f) * 75.0f : 0);
                float cool = t.mat == PAINT ? 1.0f : 1.08f;
                R = cr * d + sp * (t.mat == PAINT ? 1.0f : 0.92f);
                G = cg * d + sp * (t.mat == PAINT ? 1.0f : 0.97f);
                B = cb * d + sp * cool;
            }
            r.c[k] = rgb((int)clamp255(R), (int)clamp255(G), (int)clamp255(B));
        }
        int first = ((lo >> 4) - oy) / rows, last = ((hi >> 4) - oy) / rows;
        if (first < 0) first = 0;
        if (last >= bands) last = bands - 1;
        if (entries + (last - first + 1) > LIST_MAX) break;
        entries += last - first + 1;
        for (int k = first; k <= last; k++) count[k]++;
        span[2 * n] = first;
        span[2 * n + 1] = last;
        n++;
    }

    uint32_t acc = 0;
    for (int k = 0; k < bands; k++) { frame->start[k] = acc; acc += count[k]; count[k] = frame->start[k]; }
    frame->start[bands] = acc;
    for (int i = 0; i < n; i++)
        for (int k = span[2 * i]; k <= span[2 * i + 1]; k++) list[count[k]++] = i;

    frame->dst = &dst;
    frame->background = background;
    frame->area = area;
    frame->w = bw;
    frame->h = bh;
    frame->scale = scale;
    frame->ox = ox;
    frame->oy = oy;
    frame->rows = rows;
    frame->bands = bands;
    if (parallel && scratch[1]) parallel(this, &CarRenderer::lanes);
    else drawBands(0, 1, 0);
}
