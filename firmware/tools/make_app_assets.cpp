// Images de la voiture pour l'appli de l'autoradio, rendues par le même moteur que l'écran (car3d) :
// mêmes animations (anim.h), vues fixes, combinaisons d'ouvrants, et positions des feux pour les halos.
// Sortie : dossier donné en argument, images RGBA brutes 650x410 (.rgba) + manifest.json.
#include "../src/core/anim.h"
#include <math.h>
#include <stdio.h>
#include <stdlib.h>
#include <string>
#include <vector>

static const int VW = SPRITE_VW, VH = SPRITE_VH, W = VW * 2, H = VH * 2, BAND = 1 << 20;
static CarRenderer rd;
static std::string dir;
static FILE* manifest;
static bool firstItem = true;

// Rendu sur fond noir puis blanc : on en déduit la transparence (ombres et vitres comprises)
static void render(const CarPose& pose, const Camera& cam, const std::string& name) {
    std::vector<Color> dst(W * H), bg(W * H);
    std::vector<float> black(VW * VH * 3), white(VW * VH * 3);
    for (int pass = 0; pass < 2; pass++) {
        for (auto& c : bg) c = pass ? 0xFFFF : 0;
        dst = bg;
        Canvas cv(dst.data(), W, H);
        Rect all(0, 0, W, H), drawn = all;
        rd.render(cv, all, pose, cam, bg.data(), 0, 1, &drawn);
        std::vector<float>& o = pass ? white : black;
        std::fill(o.begin(), o.end(), 0.0f);
        for (int y = 0; y < H; y++)
            for (int x = 0; x < W; x++) {
                Color c = dst[y * W + x];
                float* p = &o[((y / 2) * VW + x / 2) * 3];
                p[0] += (c >> 11) / 4.0f * 255 / 31; p[1] += ((c >> 5) & 63) / 4.0f * 255 / 63; p[2] += (c & 31) / 4.0f * 255 / 31;
            }
    }
    std::vector<uint8_t> out(VW * VH * 4);
    for (int i = 0; i < VW * VH; i++) {
        float see = (white[3 * i] - black[3 * i] + white[3 * i + 1] - black[3 * i + 1] + white[3 * i + 2] - black[3 * i + 2]) / 765.0f;
        float al = 255 * (1 - see);
        uint8_t a = al < 4 ? 0 : (al > 251 ? 255 : (uint8_t)al);
        out[4 * i + 3] = a;
        for (int k = 0; k < 3; k++) {        // couleur non prémultipliée
            float c = a ? black[3 * i + k] * 255.0f / a : 0;
            out[4 * i + k] = (uint8_t)(c > 255 ? 255 : c + 0.5f);
        }
    }
    FILE* f = fopen((dir + "/" + name + ".rgba").c_str(), "wb");
    fwrite(out.data(), 1, out.size(), f);
    fclose(f);
}

// Feux à dessiner en halo par l'appli (clignotants, freins) : position et rayon dans l'image 650x410
static void lamps(const Camera& cam) {
    Rect view(0, 0, VW, VH);
    struct L { const char* kind; float x, y, z, r; };
    const L list[] = {
        {"turnL", -0.86f, 2.26f, 0.75f, 0.42f}, {"turnL", -0.86f, -2.52f, 1.00f, 0.42f},
        {"turnR", 0.86f, 2.26f, 0.75f, 0.42f}, {"turnR", 0.86f, -2.52f, 1.00f, 0.42f},
        {"brake", -0.78f, -2.60f, 1.00f, 0.46f}, {"brake", 0.78f, -2.60f, 1.00f, 0.46f},
    };
    fprintf(manifest, "\"lamps\":[");
    bool first = true;
    for (const L& l : list) {
        float px, py, qx, qy;
        if (!CarRenderer::project(view, cam, l.x, l.y, l.z, px, py)) continue;
        float yaw = cam.yaw * 0.0174532925f;
        float facing = (l.x > 0 ? 0.45f : -0.45f) * sinf(yaw) - (l.y > 0 ? 1.0f : -1.0f) * cosf(yaw);
        if (facing <= 0.05f) continue;
        CarRenderer::project(view, cam, l.x, l.y, l.z + l.r, qx, qy);
        fprintf(manifest, "%s{\"k\":\"%s\",\"x\":%.1f,\"y\":%.1f,\"r\":%.1f,\"s\":%.2f}", first ? "" : ",", l.kind, px, py,
                fabsf(qy - py), facing > 0.6f ? 1.0f : facing / 0.6f);
        first = false;
    }
    fprintf(manifest, "]");
}

static void still(const std::string& name, const CarPose& pose, const Camera& cam) {
    render(pose, cam, name);
    fprintf(manifest, "%s\n\"%s\":{", firstItem ? "" : ",", name.c_str());
    firstItem = false;
    lamps(cam);
    fprintf(manifest, "}");
    fprintf(stderr, "%s\n", name.c_str());
}

int main(int argc, char** argv) {
    dir = argc > 1 ? argv[1] : ".";
    rd.init(malloc(BAND * 4), nullptr, BAND, malloc(CarRenderer::workSize()));
    manifest = fopen((dir + "/manifest.json").c_str(), "w");
    fprintf(manifest, "{\"w\":%d,\"h\":%d,\"ox\":%d,\"oy\":%d,\"anims\":[", VW, VH, SPRITE_OX, SPRITE_OY);
    for (int a = 0; a < AN_COUNT; a++)
        fprintf(manifest, "%s{\"frames\":%d,\"ms\":%d}", a ? "," : "", ANIM_FRAMES[a], ANIM_MS[a]);
    fprintf(manifest, "],\"stills\":{");

    // animations : exactement celles de l'écran (pose et caméra de anim.h)
    for (int a = 0; a < AN_COUNT; a++)
        for (int f = 0; f < ANIM_FRAMES[a]; f++) {
            float t = f / (float)(ANIM_FRAMES[a] - 1);
            CarPose pose;
            pose.stand = false;
            if (a <= AN_DOOR_RR) pose.open[a] = animEase(t);
            if (a == AN_TRUNK) pose.open[5] = animEase(t);
            if (a == AN_LIGHTS) pose.low = true;
            render(pose, animCamera(a, t), "a" + std::to_string(a) + "_" + std::to_string(f));
        }
    fprintf(stderr, "animations faites\n");

    // vues fixes avec les feux (position / croisement / route)
    const char* lightNames[] = {"off", "pos", "low", "high"};
    for (int l = 0; l < 4; l++) {
        CarPose p;
        p.stand = false;
        p.pos = l >= 1; p.low = l == 2; p.high = l == 3;
        still(std::string("front_") + lightNames[l], p, SPRITE_CAMS[SV_FRONT]);
        still(std::string("rear_") + lightNames[l], p, SPRITE_CAMS[SV_REAR]);
        CarPose r = p;
        r.reverse = true;
        still(std::string("reverse_") + lightNames[l], r, SPRITE_CAMS[SV_REVERSE]);
    }
    // une porte ou le coffre : fin de l'animation, avec les lumières
    for (int v = SV_DOOR_FL; v <= SV_TRUNK; v++)
        for (int l = 0; l < 2; l++) {
            CarPose p;
            p.stand = false;
            p.pos = p.low = l == 1;
            p.open[v == SV_TRUNK ? 5 : v - SV_DOOR_FL] = 1;
            still("view" + std::to_string(v) + (l ? "_low" : "_off"), p, SPRITE_CAMS[v]);
        }
    // plusieurs ouvrants (ou le capot) : même choix de caméra que l'écran
    for (int m = 1; m < 64; m++) {
        int count = __builtin_popcount(m);
        if (count == 1 && m != 16) continue;               // une porte ou le hayon seul : vues ci-dessus
        CarPose p;
        p.stand = false;
        for (int i = 0; i < 6; i++) p.open[i] = (m >> i) & 1 ? 1 : 0;
        bool left = (m & 1) || (m & 4), right = (m & 2) || (m & 8);
        Camera cam = {0, 66, 15.0f};
        if (count == 1) cam = {205, 34, 10.6f};
        else if (left && !right) cam = {270, 45, 11.8f};
        else if (right && !left) cam = {90, 45, 11.8f};
        still("open" + std::to_string(m), p, cam);
    }
    fprintf(manifest, "}}\n");
    fclose(manifest);
}
