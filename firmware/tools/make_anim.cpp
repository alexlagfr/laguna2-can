// Rend les images des animations en 325x205 (RGBA prémultiplié) ; tools/pack_anim.py les compresse.
#include "../src/core/anim.h"
#include <stdio.h>
#include <stdlib.h>
#include <vector>

static const int W = SPRITE_VW * 2, H = SPRITE_VH * 2, OW = SPRITE_VW / 2, OH = SPRITE_VH / 2, BAND = 1 << 20;

int main() {
    CarRenderer rd;
    rd.init(malloc(BAND * 4), nullptr, BAND, malloc(CarRenderer::workSize()));
    std::vector<Color> dst(W * H), bg(W * H);
    std::vector<float> black(OW * OH * 3), white(OW * OH * 3);
    for (int a = 0; a < AN_COUNT; a++) {
        for (int f = 0; f < ANIM_FRAMES[a]; f++) {
            float t = f / (float)(ANIM_FRAMES[a] - 1);
            CarPose pose;
            pose.stand = false;                        // le plateau est dessiné par l'écran, à la couleur du thème
            if (a <= AN_DOOR_RR) pose.open[a] = animEase(t);
            if (a == AN_TRUNK) pose.open[5] = animEase(t);
            if (a == AN_LIGHTS) pose.low = true;
            for (int pass = 0; pass < 2; pass++) {
                for (auto& c : bg) c = pass ? 0xFFFF : 0;
                dst = bg;
                Canvas cv(dst.data(), W, H);
                Rect all(0, 0, W, H), drawn = all;
                rd.render(cv, all, pose, animCamera(a, t), bg.data(), 0, 1, &drawn);
                std::vector<float>& o = pass ? white : black;
                std::fill(o.begin(), o.end(), 0.0f);
                for (int y = 0; y < H / 4 * 4; y++)
                    for (int x = 0; x < OW * 4; x++) {
                        Color c = dst[y * W + x];
                        float* p = &o[((y / 4) * OW + x / 4) * 3];
                        if (y / 4 >= OH) continue;
                        p[0] += (c >> 11) / 16.0f * 255 / 31; p[1] += ((c >> 5) & 63) / 16.0f * 255 / 63; p[2] += (c & 31) / 16.0f * 255 / 31;
                    }
            }
            std::vector<uint8_t> out(OW * OH * 4);
            for (int i = 0; i < OW * OH; i++) {
                float see = (white[3 * i] - black[3 * i] + white[3 * i + 1] - black[3 * i + 1] + white[3 * i + 2] - black[3 * i + 2]) / 765.0f;
                float al = 255 * (1 - see);
                out[4 * i + 3] = al < 6 ? 0 : (al > 249 ? 255 : (uint8_t)al);
                for (int k = 0; k < 3; k++) out[4 * i + k] = (uint8_t)(black[3 * i + k] + 0.5f);
            }
            fwrite(out.data(), 1, out.size(), stdout);
        }
        fprintf(stderr, "animation %d/%d\n", a + 1, AN_COUNT);
    }
}
