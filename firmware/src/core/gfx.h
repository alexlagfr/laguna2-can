// Moteur 2D minimal sur tampon RGB565, avec anticrénelage. Aucune dépendance Arduino.
#pragma once
#include <stdint.h>

// Vrai pendant que l'affichage recopie une bande d'image depuis la PSRAM (fourni par la carte, nul ailleurs).
// Le second cœur attend alors avant ses grosses lectures/écritures en PSRAM : sinon la copie prend du retard
// et l'image saute (lignes, décalage).
extern volatile const uint8_t* busBusy;
// Journal d'événements de la carte (nul ailleurs)
extern void (*traceHook)(const char* what);
inline void traceEvent(const char* what) { if (traceHook) traceHook(what); }

inline void busWait() {
    if (busBusy) while (*busBusy) {}
}

struct Glyph { uint16_t code; uint16_t adv; int16_t xo, yo; uint16_t w, h; uint32_t off; };
struct Font { const uint8_t* bits; const Glyph* glyphs; int count; int capTop; int capH; };

typedef uint16_t Color;

constexpr Color rgb(int r, int g, int b) {
    return (Color)(((r & 0xF8) << 8) | ((g & 0xFC) << 3) | (b >> 3));
}

// Mélange a (0..255) de fg sur bg
inline Color mix(Color bg, Color fg, int a) {
    if (a >= 250) return fg;
    if (a <= 4) return bg;
    uint32_t al = (a + 4) >> 3;   // 0..32
    uint32_t b = (bg | ((uint32_t)bg << 16)) & 0x07E0F81F;
    uint32_t f = (fg | ((uint32_t)fg << 16)) & 0x07E0F81F;
    uint32_t r = ((((f - b) * al) >> 5) + b) & 0x07E0F81F;
    return (Color)(r | (r >> 16));
}

struct Rect {
    int x = 0, y = 0, w = 0, h = 0;
    Rect() {}
    Rect(int x_, int y_, int w_, int h_) : x(x_), y(y_), w(w_), h(h_) {}
    int cx() const { return x + w / 2; }
    int cy() const { return y + h / 2; }
    int right() const { return x + w; }
    int bottom() const { return y + h; }
};

enum Align { LEFT, CENTER, RIGHT };

class Canvas {
public:
    Color* px = nullptr;
    int w = 0, h = 0;
    Rect clip;

    Canvas() {}
    Canvas(Color* p, int w_, int h_) { attach(p, w_, h_); }
    void attach(Color* p, int w_, int h_) { px = p; w = w_; h = h_; clip = Rect(0, 0, w_, h_); }
    void setClip(const Rect& r);
    void resetClip() { clip = Rect(0, 0, w, h); }

    void blend(int x, int y, Color c, int a);
    void fill(const Rect& r, Color c);
    void fillAlpha(const Rect& r, Color c, int a);
    void gradientV(const Rect& r, Color top, Color bottom);
    void roundRect(const Rect& r, int radius, Color c, int a = 255);
    void roundFrame(const Rect& r, int radius, int thick, Color c);
    void disc(float cx, float cy, float rad, Color c, int a = 255);
    void line(float x0, float y0, float x1, float y1, float width, Color c, int a = 255);
    // Arc d'anneau ; angles en degrés, 0 = à droite, sens horaire (repère écran)
    void arc(float cx, float cy, float rIn, float rOut, float a0, float a1, Color c, int a = 255);
    // Halo radial additif
    void glow(float cx, float cy, float rad, Color c, int strength, float squash = 1);   // squash < 1 : ellipse aplatie
    void alphaMap(int x, int y, int mw, int mh, const uint8_t* a4, Color c, int a = 255);

    // y désigne le haut des majuscules/chiffres
    int text(int x, int y, const char* s, const Font& f, Color c, Align al = LEFT);
    // Tronque avec « … » si plus large que maxW
    void textFit(int x, int y, int maxW, const char* s, const Font& f, Color c, Align al = LEFT);
};

int textWidth(const char* s, const Font& f);
uint32_t utf8Next(const char*& s);
