// Rend sur PC les vues de la voiture et leurs calques de lumière (rendu 2x puis réduit : bords lissés).
#include "../src/core/car3d.h"
#include "../src/core/sprites.h"
#include <stdio.h>
#include <stdlib.h>
#include <vector>

static const int W = SPRITE_VW * 2, H = SPRITE_VH * 2, BAND = 1 << 20;
struct Img { std::vector<float> r, g, b; };                // 1x, unités 565

static Img render(CarRenderer& rd, const CarPose& pose, const Camera& cam, Color ground) {
    static std::vector<Color> dst(W * H), bg(W * H);
    for (auto& c : bg) c = ground;
    for (auto& c : dst) c = ground;
    Canvas cv(dst.data(), W, H);
    Rect all(0, 0, W, H), drawn = all;
    rd.render(cv, all, pose, cam, bg.data(), 0, 1, &drawn);
    Img o;
    o.r.resize(SPRITE_VW * SPRITE_VH); o.g = o.r; o.b = o.r;
    for (int y = 0; y < SPRITE_VH; y++)
        for (int x = 0; x < SPRITE_VW; x++)
            for (int k = 0; k < 4; k++) {
                Color c = dst[(y * 2 + k / 2) * W + x * 2 + k % 2];
                int i = y * SPRITE_VW + x;
                o.r[i] += (c >> 11) / 4.0f; o.g[i] += ((c >> 5) & 63) / 4.0f; o.b[i] += (c & 31) / 4.0f;
            }
    return o;
}

struct Packed { int x = 0, y = 0, w = 0, h = 0; std::vector<uint16_t> d; };

int main() {
    CarRenderer rd;
    rd.init(malloc(BAND * 4), nullptr, BAND, malloc(CarRenderer::workSize()));
    std::vector<Packed> bodies, layers;
    for (int v = 0; v < SV_COUNT; v++) {
        CarPose base;
        base.parts = CarPose::CAR;
        static const int DOOR[SV_COUNT] = {-1, -1, -1, 0, 1, 2, 3, 5};
        if (DOOR[v] >= 0) base.open[DOOR[v]] = 1;
        Img black = render(rd, base, SPRITE_CAMS[v], 0), white = render(rd, base, SPRITE_CAMS[v], 0xFFFF);
        std::vector<int> alpha(SPRITE_VW * SPRITE_VH);
        int x0 = SPRITE_VW, y0 = SPRITE_VH, x1 = 0, y1 = 0;
        for (int i = 0; i < (int)alpha.size(); i++) {
            float see = ((white.r[i] - black.r[i]) / 31 + (white.g[i] - black.g[i]) / 63 + (white.b[i] - black.b[i]) / 31) / 3;
            int a = (int)(256 * (1 - see) + 0.5f);
            alpha[i] = a < 8 ? 0 : (a > 248 ? 256 : a);
            if (!alpha[i]) continue;
            int x = i % SPRITE_VW, y = i / SPRITE_VW;
            if (x < x0) x0 = x; if (x >= x1) x1 = x + 1; if (y < y0) y0 = y; if (y >= y1) y1 = y + 1;
        }
        auto color = [&](int i) { return (uint16_t)(((int)(black.r[i] + 0.5f) << 11) | ((int)(black.g[i] + 0.5f) << 5) | (int)(black.b[i] + 0.5f)); };
        Packed p;
        p.x = x0 - SPRITE_OX; p.y = y0 - SPRITE_OY; p.w = x1 - x0; p.h = y1 - y0;
        for (int y = y0; y < y1; y++)
            for (int x = x0; x < x1;) {
                int i = y * SPRITE_VW, skip = 0, solid = 0, blend = 0;
                while (x + skip < x1 && !alpha[i + x + skip]) skip++;
                x += skip;
                while (x + solid < x1 && alpha[i + x + solid] == 256) solid++;
                while (x + solid + blend < x1 && alpha[i + x + solid + blend] > 0 && alpha[i + x + solid + blend] < 256) blend++;
                p.d.push_back(skip); p.d.push_back(solid); p.d.push_back(blend);
                for (int k = 0; k < solid; k++) p.d.push_back(color(i + x + k));
                x += solid;
                for (int k = 0; k < blend; k++) { p.d.push_back(color(i + x + k)); p.d.push_back(alpha[i + x + k]); }
                x += blend;
            }
        bodies.push_back(p);

        auto lamp = [&](int mask) {          // 1 veilleuses, 2 croisement, 4 route, 8 frein, 16 clig.G, 32 clig.D, 64 recul, 128 AB av, 256 AB ar
            CarPose q = base;
            q.pos = mask & 1; q.low = mask & 2; q.high = mask & 4; q.brake = mask & 8; q.turnL = mask & 16;
            q.turnR = mask & 32; q.reverse = mask & 64; q.fogF = mask & 128; q.fogR = mask & 256;
            return render(rd, q, SPRITE_CAMS[v], 0);
        };
        static const int ON[SL_COUNT][2] = {{1, 0}, {2, 0}, {4, 0}, {8, 0}, {9, 1}, {16, 0}, {18, 2}, {32, 0}, {34, 2}, {64, 0}, {128, 0}, {256, 0}};
        for (int l = 0; l < SL_COUNT; l++) {
            Img on = lamp(ON[l][0]), off = ON[l][1] ? lamp(ON[l][1]) : black;
            Packed q;
            auto delta = [&](int i) {
                auto half = [](float d, int lim) { int k = (int)lroundf(d / 2); return k < -lim ? -lim : (k >= lim ? lim - 1 : k); };
                return (uint16_t)(((half(on.r[i] - off.r[i], 16) & 31) << 11) | ((half(on.g[i] - off.g[i], 32) & 63) << 5) |
                                  (half(on.b[i] - off.b[i], 16) & 31));
            };
            int bx0 = SPRITE_VW, by0 = SPRITE_VH, bx1 = 0, by1 = 0;
            for (int y = 0; y < SPRITE_VH; y++)
                for (int x = 0; x < SPRITE_VW;) {
                    if (!delta(y * SPRITE_VW + x)) { x++; continue; }
                    int n = 0;
                    while (x + n < SPRITE_VW && delta(y * SPRITE_VW + x + n)) n++;
                    q.d.push_back(x - SPRITE_OX + 1024); q.d.push_back(y - SPRITE_OY + 1024); q.d.push_back(n);
                    for (int k = 0; k < n; k++) q.d.push_back(delta(y * SPRITE_VW + x + k));
                    if (x < bx0) bx0 = x; if (x + n > bx1) bx1 = x + n; if (y < by0) by0 = y; if (y + 1 > by1) by1 = y + 1;
                    x += n;
                }
            if (bx1 > bx0) { q.x = bx0 - SPRITE_OX; q.y = by0 - SPRITE_OY; q.w = bx1 - bx0; q.h = by1 - by0; }
            layers.push_back(q);
        }
        fprintf(stderr, "vue %d/%d\n", v + 1, SV_COUNT);
    }
    size_t total = 0;
    puts("// Généré par tools/make_sprites.sh : ne pas modifier à la main.\n#pragma once");
    auto data = [&](const char* kind, int n, const Packed& p) {
        printf("static const uint16_t SP_%s%d[] = {", kind, n);
        for (size_t i = 0; i < p.d.size(); i++) printf("%s%u,", i % 24 ? "" : "\n", p.d[i]);
        puts(p.d.empty() ? "0};" : "};");
        total += p.d.size() * 2;
    };
    for (int i = 0; i < (int)bodies.size(); i++) data("B", i, bodies[i]);
    for (int i = 0; i < (int)layers.size(); i++) data("L", i, layers[i]);
    auto entry = [&](const char* kind, int n, const Packed& p) { printf("{%d,%d,%d,%d,SP_%s%d,%zu},\n", p.x, p.y, p.w, p.h, kind, n, p.d.size()); };
    puts("static const SpriteImage SPRITE_BODY[SV_COUNT] = {");
    for (int i = 0; i < SV_COUNT; i++) entry("B", i, bodies[i]);
    puts("};\nstatic const SpriteImage SPRITE_LAYERS[SV_COUNT][SL_COUNT] = {");
    for (int v = 0; v < SV_COUNT; v++) {
        puts("{");
        for (int l = 0; l < SL_COUNT; l++) entry("L", v * SL_COUNT + l, layers[v * SL_COUNT + l]);
        puts("},");
    }
    puts("};");
    fprintf(stderr, "%zu Ko en flash\n", total / 1024);
}
