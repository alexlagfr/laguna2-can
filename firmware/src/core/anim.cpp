#include "anim.h"
#include "../assets/car_anim_stamp.h"     // change à chaque génération : force la recompilation

// Les images sont incluses telles quelles dans le programme (chemin relatif à la racine du projet)
asm(".section .rodata\n.balign 4\n.global car_anim_data\ncar_anim_data:\n.incbin \"src/assets/car_anim.bin\"\n.previous\n");
extern "C" const uint8_t car_anim_data[];

static uint32_t u32(uint32_t at) { uint32_t v; memcpy(&v, car_anim_data + at, 4); return v; }
static uint16_t u16(const uint8_t* p) { return (uint16_t)(p[0] | p[1] << 8); }

Rect animDraw(int anim, int n, Color* buf, int stride, int ox, int oy, const Rect& clip) {
    uint32_t head = 8 + anim * 12;
    if (n < 0 || n >= (int)u32(head)) return Rect();
    const uint8_t* pal = car_anim_data + u32(head + 4);            // 256 x (couleur prémultipliée, opacité)
    const uint8_t* d = car_anim_data + u32(u32(head + 8) + 4 * n);
    int fx = u16(d), fy = u16(d + 2), w = u16(d + 4), h = u16(d + 6);
    d += 8;
    uint16_t color[256];
    uint16_t alpha[256];
    memcpy(color, pal, 512);
    memcpy(alpha, pal + 512, 512);
    int x0 = ox - SPRITE_OX + 2 * fx, y0 = oy - SPRITE_OY + 2 * fy;
    for (int row = 0; row < h; row++) {
        for (int x = 0; x < w;) {
            int skip = u16(d), run = u16(d + 2);
            d += 4;
            x += skip;
            for (int dy = 0; dy < 2; dy++) {                       // chaque point devient un carré de 2 x 2
                int y = y0 + 2 * row + dy;
                if (y < clip.y || y >= clip.bottom()) continue;
                Color* line = buf + y * stride;
                for (int i = 0; i < run; i++) {
                    int k = d[i], a = alpha[k], X = x0 + 2 * (x + i);
                    if (X < clip.x || X + 1 >= clip.right()) continue;
                    uint16_t c = color[k];
                    if (a >= 250) { line[X] = c; line[X + 1] = c; continue; }
                    int keep = 256 - a;
                    for (int p = X; p < X + 2; p++) {
                        int bg = line[p];
                        int r = (c >> 11) + (((bg >> 11) * keep) >> 8), g = ((c >> 5) & 63) + ((((bg >> 5) & 63) * keep) >> 8),
                            b = (c & 31) + (((bg & 31) * keep) >> 8);
                        line[p] = (Color)((r > 31 ? 31 : r) << 11 | (g > 63 ? 63 : g) << 5 | (b > 31 ? 31 : b));
                    }
                }
            }
            d += run;
            x += run;
        }
    }
    int a = x0 < clip.x ? clip.x : x0, b = y0 < clip.y ? clip.y : y0;
    int c = x0 + 2 * w > clip.right() ? clip.right() : x0 + 2 * w, e = y0 + 2 * h > clip.bottom() ? clip.bottom() : y0 + 2 * h;
    return c > a && e > b ? Rect(a, b, c - a, e - b) : Rect();
}
