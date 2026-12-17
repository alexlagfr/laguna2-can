#include "ui.h"
#include "sprites.h"
#include "anim.h"
#include "../assets/fonts.h"
#include "../assets/icons.h"
#include <math.h>
#include <stdio.h>
#include <string.h>

namespace {

const Color BG_TOP = rgb(17, 22, 31), BG_BOT = rgb(5, 7, 10);
const Color CARD = rgb(22, 28, 38), EDGE = rgb(42, 52, 68), TRACK = rgb(36, 44, 58);
const Color TXT = rgb(240, 244, 250), MUTED = rgb(128, 142, 164), DIM = rgb(48, 56, 70);
const Color GREEN = rgb(40, 222, 120), BLUE = rgb(50, 140, 255), AMBER = rgb(255, 170, 0), RED = rgb(255, 54, 64);
const Color THEMES[THEME_COUNT] = {rgb(255, 205, 0), rgb(30, 150, 255), rgb(255, 55, 45), rgb(0, 230, 240)};

const float TACH_A0 = 135, TACH_SPAN = 270, TACH_MAX = 7000;

const char* OPEN_NAMES[OPENING_COUNT] = {
    "Porte conducteur", "Porte passager", "Porte arrière gauche", "Porte arrière droite", "Capot", "Coffre"};
const char* DAYS[7] = {"dimanche", "lundi", "mardi", "mercredi", "jeudi", "vendredi", "samedi"};
const char* MONTHS[13] = {"", "janvier", "février", "mars", "avril", "mai", "juin", "juillet",
                          "août", "septembre", "octobre", "novembre", "décembre"};

struct Hash {
    uint32_t h = 2166136261u;
    Hash& add(uint32_t x) { for (int i = 0; i < 4; i++) { h ^= (x >> (8 * i)) & 255; h *= 16777619u; } return *this; }
    Hash& str(const char* s) { while (*s) { h ^= (uint8_t)*s++; h *= 16777619u; } return *this; }
};

float approach(float cur, float target, float dt, float tau) {
    return cur + (target - cur) * (1.0f - expf(-dt / tau));
}
float approachAngle(float cur, float target, float dt, float tau) {
    float d = fmodf(target - cur + 540.0f, 360.0f) - 180.0f;
    return cur + d * (1.0f - expf(-dt / tau));
}
void fmtTime(char* out, size_t n, float sec) {
    int s = sec < 0 ? 0 : (int)sec;
    snprintf(out, n, "%d:%02d", s / 60, s % 60);
}
const char* gearText(const Vehicle& v) {
    if (!v.canAlive) return "--";
    if (v.reverse) return "R";
    if (v.neutral) return "N";
    static const char* const N[] = {"1", "2", "3", "4", "5", "6"};
    if (v.gear >= 1 && v.gear <= 6) return N[v.gear - 1];
    return "--";
}
void cruiseText(const Vehicle& v, char* label, size_t n, Color& col) {
    const char* what = "Régul. / Limit.";
    col = MUTED;
    switch (v.cruise) {
        case CR_REG_ON:    what = "Régulateur actif"; col = GREEN; break;
        case CR_LIM_ON:    what = "Limiteur actif"; col = AMBER; break;
        case CR_REG_READY: what = "Régulateur prêt"; col = TXT; break;
        case CR_LIM_READY: what = "Limiteur prêt"; col = TXT; break;
        case CR_REG_PAUSE: what = "Régulateur en pause"; col = MUTED; break;
        case CR_LIM_PAUSE: what = "Limiteur en pause"; col = MUTED; break;
        default: break;
    }
    snprintf(label, n, "%s", what);
}

struct Reading { char value[24]; const char* unit; float frac; Color col; };

Color fuelColor(float litres, const Settings& s) { return litres < s.fuelRed ? RED : (litres < s.fuelAmber ? AMBER : GREEN); }

Reading readSensor(uint8_t id, const Vehicle& v, const Media& m, const Settings& s, const Assist& as, Color accent) {
    Reading r = {"--", "", -1, accent};
    if (id >= S_CUSTOM0 && id < S_CUSTOM0 + CUSTOM_COUNT) {
        int i = id - S_CUSTOM0;
        const CustomChannel& c = s.custom[i];
        r.unit = c.unit;
        if (c.enabled && v.customValid[i]) {
            float x = v.custom[i];
            snprintf(r.value, sizeof r.value, fabsf(x) < 100 && x != (int)x ? "%.1f" : "%.0f", x);
            r.frac = c.max > c.min ? (x - c.min) / (c.max - c.min) : -1;
        }
        return r;
    }
    switch (id) {
        case S_COOLANT:
            r.unit = "°C";
            if (v.coolantValid) {
                snprintf(r.value, sizeof r.value, "%d", v.coolant);
                r.frac = (v.coolant - 20) / 100.0f;
                r.col = v.coolant < 60 ? BLUE : (v.coolant > 105 ? RED : GREEN);
            }
            break;
        case S_THROTTLE:
            r.unit = "%";
            if (v.rpmValid) { snprintf(r.value, sizeof r.value, "%d", v.throttle); r.frac = v.throttle / 100.0f; }
            break;
        case S_STEERING:
            r.unit = "°";
            {   // sans donnée, le volant est au milieu
                float angle = v.steeringValid ? v.steering : 0;
                snprintf(r.value, sizeof r.value, "%.0f", fabsf(angle));
                r.unit = angle > 2 ? "° droite" : (angle < -2 ? "° gauche" : "°");
            }
            break;
        case S_SPEED:
            r.unit = "km/h";
            if (v.speedValid) { snprintf(r.value, sizeof r.value, "%d", (int)v.speed); r.frac = v.speed / 220.0f; }
            break;
        case S_RPM:
            r.unit = "tr/min";
            if (v.rpmValid) { snprintf(r.value, sizeof r.value, "%d", v.rpm / 10 * 10); r.frac = v.rpm / TACH_MAX; }
            break;
        case S_CRUISE:
            r.unit = "km/h";
            if (v.cruise != CR_OFF) {
                char tmp[40];
                cruiseText(v, tmp, sizeof tmp, r.col);
                if (v.cruiseTarget) snprintf(r.value, sizeof r.value, "%d", v.cruiseTarget);
            } else {
                snprintf(r.value, sizeof r.value, "OFF");
                r.unit = "";
                r.col = MUTED;
            }
            break;
        case S_CLOCK:
            if (m.clockValid) snprintf(r.value, sizeof r.value, "%02d:%02d", m.hour, m.minute);
            break;
        case S_MEDIA:
            if (m.title[0]) snprintf(r.value, sizeof r.value, "%.23s", m.title);
            if (m.duration > 0) r.frac = m.elapsed / m.duration;
            break;
        case S_GEAR:
            snprintf(r.value, sizeof r.value, "%s", gearText(v));
            break;
        case S_FUEL_LEVEL:
            r.unit = "L";
            if (as.levelValid) {
                snprintf(r.value, sizeof r.value, "%d", (int)(as.level + 0.5f));
                r.frac = as.level / s.tankL;
                r.col = fuelColor(as.level, s);
            }
            break;
        case S_FUEL_RATE:
            r.unit = "L/100";
            if (as.flowValid) {
                if (as.moving) {
                    snprintf(r.value, sizeof r.value, as.l100 < 100 ? "%.1f" : "99", as.l100);
                    r.frac = as.l100 / 25;
                    r.col = as.l100 > 15 ? RED : (as.l100 > 9 ? AMBER : GREEN);
                } else {
                    snprintf(r.value, sizeof r.value, "%.1f", as.flowLh);
                    r.unit = "L/h";
                    r.frac = as.flowLh / 10;
                }
            }
            break;
        default:
            r.value[0] = 0;
    }
    return r;
}

void bar(Canvas& c, const Rect& r, float frac, Color col) {
    c.roundRect(r, r.h / 2, TRACK);
    if (frac > 1) frac = 1;
    if (frac > 0) c.roundRect(Rect(r.x, r.y, (int)(r.h + (r.w - r.h) * frac), r.h), r.h / 2, col);
}

void card(Canvas& c, const Rect& r) {
    c.roundRect(r, 16, CARD);
    c.roundFrame(r, 16, 1, EDGE);
}

}  // namespace

const char* sensorName(uint8_t sensor, const Settings& s) {
    if (sensor >= S_CUSTOM0 && sensor < S_CUSTOM0 + CUSTOM_COUNT) {
        const CustomChannel& c = s.custom[sensor - S_CUSTOM0];
        return c.enabled && c.name[0] ? c.name : "Capteur perso";
    }
    static const char* names[] = {"Température eau", "Papillon", "Angle volant", "Vitesse", "Régime moteur",
                                  "Régul. / Limit.", "Heure", "Musique", "Boîte", "—", "Carburant", "Conso instantanée"};
    static_assert(sizeof names / sizeof names[0] == S_BUILTIN_END, "noms");
    return sensor < S_BUILTIN_END ? names[sensor] : "—";
}

void Ui::init(Color* bgBuf, CarRenderer* r, Color* stillBuf, Color* dryBuf, uint8_t* maskBuf) {
    dry = dryBuf;
    still = stillBuf;
    carMask = maskBuf;
    bg.attach(bgBuf, SCREEN_W, SCREEN_H);
    renderer = r;
    cam.yaw = 215;
    cam.pitch = 18;
}

void Ui::buttonPressed() {
    if (overlay != OV_NONE) { dismissed = true; overlay = OV_NONE; return; }
    // ce qui est ouvert a déjà été vu sur la page Voiture : pas de pop-up en la quittant
    if (page == PAGE_CAR && (lastClosed || wasReverse)) dismissed = true;
    uint8_t mask = s ? s->pageMask : (uint8_t)((1 << PAGE_COUNT) - 1);
    for (int k = 1; k <= PAGE_COUNT; k++) {
        Page p = (Page)((page + k) % PAGE_COUNT);
        if (mask & (1 << p)) { page = p; return; }
    }
}

bool Ui::dirty(int slot, uint32_t key) {
    key |= 1;
    if (drawn[buf][slot] == key) return false;
    drawn[buf][slot] = key;
    changed = true;
    return true;
}

void Ui::restore(const Rect& r) {
    int x0 = r.x < 0 ? 0 : r.x, y0 = r.y < 0 ? 0 : r.y;
    int x1 = r.right() > SCREEN_W ? SCREEN_W : r.right(), y1 = r.bottom() > SCREEN_H ? SCREEN_H : r.bottom();
    for (int y = y0; y < y1 && x1 > x0; y++)
        memcpy(out.px + y * SCREEN_W + x0, bg.px + y * SCREEN_W + x0, (x1 - x0) * sizeof(Color));
}

void Ui::computeLayout() {
    safe = Rect(s->marginL, s->marginT, SCREEN_W - s->marginL - s->marginR, SCREEN_H - s->marginT - s->marginB);
    top = Rect(safe.x, safe.y, safe.w, 48);
    bottom = Rect(safe.x, safe.bottom() - 52, safe.w, 52);
    mid = Rect(safe.x, top.bottom() + 6, safe.w, bottom.y - top.bottom() - 12);
}

void Ui::tachGeometry(float& cx, float& cy, float& r) const {
    r = mid.h * 0.55f;
    float maxR = (mid.w - 2 * 232 - 24) / 2.0f;
    if (r > maxR) r = maxR;
    cx = mid.cx();
    cy = mid.y + r + 6;
}

void Ui::updateOverlay() {
    bool anyOpen = v->anyOpen();
    bool lowOn = v->low || v->high;
    bool lowEdge = lowOn && !wasLow, fogEdge = (v->fogF && !wasFog);
    wasLow = lowOn;
    if (lowEdge) lightsAt = now;
    wasFog = v->fogF;
    if (!anyOpen && !v->reverse && overlayUntil == 0) dismissed = false;
    if (v->reverse && !wasReverse) dismissed = false;
    wasReverse = v->reverse;

    // un nouvel ouvrant réaffiche l'alerte même si on l'avait fermée
    static_assert(OPENING_COUNT <= 8, "masque");
    uint32_t mask = 0;
    for (int i = 0; i < OPENING_COUNT; i++) mask |= (v->open[i] ? 1u : 0u) << i;
    if (mask & ~lastClosed) dismissed = false;
    lastClosed = mask;

    Overlay want = OV_NONE;
    if (anyOpen && s->popupDoors && !dismissed) want = OV_DOORS;
    else if (v->reverse && s->popupReverse && !dismissed) want = OV_REVERSE;
    else if (s->popupLights && (lowEdge || fogEdge)) want = OV_LIGHTS;

    // la page Voiture montre déjà tout : pas de pop-up, l'animation s'y joue directement
    if (page == PAGE_CAR) {
        want = OV_NONE;
        overlay = OV_NONE;
    }

    if (want == OV_DOORS || want == OV_REVERSE) {
        if (overlay != want) { overlay = want; overlayStart = now; }
        overlayUntil = now + (want == OV_DOORS ? 1400 : 800);   // temps de voir la fermeture
    } else if (want == OV_LIGHTS && s->lightsSec) {
        if (overlay == OV_NONE || overlay == OV_LIGHTS) {
            overlay = OV_LIGHTS;
            overlayStart = now;
            overlayUntil = now + s->lightsSec * 100;
        }
    } else if (overlay != OV_NONE && now >= overlayUntil) {
        overlay = OV_NONE;
        overlayUntil = 0;
    }
    if (overlay == OV_NONE) overlayUntil = 0;
}

// ------------------------------------------------------------------ fond statique
void Ui::drawBackground() {
    bg.resetClip();
    bg.fill(Rect(0, 0, SCREEN_W, SCREEN_H), BG_BOT);
    bg.gradientV(safe, BG_TOP, BG_BOT);
    bg.fill(Rect(safe.x, top.bottom() + 2, safe.w, 1), EDGE);
    bg.fill(Rect(safe.x, bottom.y - 4, safe.w, 1), EDGE);
    if (overlay != OV_NONE) return;

    if (page == PAGE_HOME) {
        card(bg, Rect(mid.x + mid.w - 460, mid.y + 4, 452, mid.h - 108));
        for (int i = 0; i < 4; i++) {
            int w = (mid.w - 40) / 4;
            card(bg, Rect(mid.x + 8 + i * (w + 8), mid.bottom() - 92, w, 90));
        }
    } else if (page == PAGE_DRIVE) {
        float cx, cy, r;
        tachGeometry(cx, cy, r);
        bg.arc(cx, cy, r - 24, r, TACH_A0, TACH_A0 + TACH_SPAN, TRACK);
        float red = TACH_A0 + TACH_SPAN * s->redlineRpm / TACH_MAX;
        bg.arc(cx, cy, r + 3, r + 9, red, TACH_A0 + TACH_SPAN, RED);
        float shift = TACH_A0 + TACH_SPAN * s->shiftRpm / TACH_MAX;
        bg.arc(cx, cy, r + 3, r + 9, shift, red, AMBER);
        for (int k = 0; k <= 70; k++) {
            float a = (TACH_A0 + TACH_SPAN * k / 70.0f) * 0.0174532925f;
            float len = k % 10 == 0 ? 16 : (k % 5 == 0 ? 11 : 6);
            bg.line(cx + cosf(a) * (r - 28), cy + sinf(a) * (r - 28), cx + cosf(a) * (r - 28 - len), cy + sinf(a) * (r - 28 - len),
                    k % 10 == 0 ? 3.0f : 1.6f, k * 100 >= s->redlineRpm ? RED : (k % 5 == 0 ? MUTED : DIM));
            if (k % 10 == 0) {
                char t[4];
                snprintf(t, sizeof t, "%d", k / 10);
                bg.text((int)(cx + cosf(a) * (r - 62)), (int)(cy + sinf(a) * (r - 62)) - 8, t, F22,
                        k * 100 >= s->redlineRpm ? RED : MUTED, CENTER);
            }
        }
        int h = (mid.h - 24) / 3;
        for (int i = 0; i < 6; i++) {
            int x = i < 3 ? mid.x + 6 : mid.right() - 226;
            card(bg, Rect(x, mid.y + 4 + (i % 3) * (h + 8), 220, h));
        }
    } else if (page == PAGE_FUEL) {
        Rect a, b, c, d;
        fuelLayout(a, b, c, d);
        card(bg, a);
        card(bg, b);
        card(bg, c);
        card(bg, d);
    } else {
        card(bg, Rect(mid.right() - 292, mid.y + 4, 284, mid.h - 8));
    }
}

// ------------------------------------------------------------------ bandeaux
void Ui::updateToast() {
    auto show = [&](const char* t, Color c, uint32_t ms) {
        snprintf(toast, sizeof toast, "%s", t);
        toastCol = c;
        toastUntil = now + ms;
    };
    int belt = v->canAlive && v->beltValid ? v->belt : -1;
    if (belt >= 0 && lastBelt >= 0 && belt != lastBelt && s->popupBelt)
        show(belt ? "Ceinture bouclée" : "Ceinture débouclée", belt ? GREEN : AMBER, s->toastSec * 100);
    lastBelt = belt;
    int lock = v->canAlive && v->lockValid ? v->locked : -1;
    if (lock >= 0 && lastLock >= 0 && lock != lastLock && s->popupLock)
        show(lock ? "Portes verrouillées" : "Portes déverrouillées", lock ? BLUE : AMBER, s->toastSec * 100);
    lastLock = lock;
    if (assist.resetCount != lastReset) {
        if (lastReset != UINT32_MAX) show("Consommation remise à zéro", GREEN, 3000);
        lastReset = assist.resetCount;
    }
    if (m->volumeSeq != lastVolumeSeq) {
        if ((lastVolumeSeq || m->volumeSeq) && s->popupVolume) volumeUntil = now + 2500;
        lastVolumeSeq = m->volumeSeq;
    }
    if (toast[0] && (int32_t)(now - toastUntil) >= 0) toast[0] = 0;
}

void Ui::drawTopBar() {
    updateToast();
    // heure (sauf sur l'accueil où elle est géante)
    // coin gauche : réglable (TL_AUTO : heure hors accueil, sinon température extérieure ou nom de la voiture)
    char t[24] = "";
    bool homeClock = page == PAGE_HOME && overlay == OV_NONE;
    uint8_t tl = s->topLeft;
    if (tl == TL_CLOCK || (tl == TL_AUTO && !homeClock)) {
        if (m->clockValid) snprintf(t, sizeof t, "%02d:%02d", m->hour, m->minute);
        else snprintf(t, sizeof t, "--:--");
    }
    Rect rl(top.x + 4, top.y, 170, top.h);
    char out_[16] = "";
    if ((tl == TL_AUTO && homeClock) || tl == TL_TEMP) {
        if (m->outValid) {
            int deg = (int)lroundf(m->outTemp);
            snprintf(out_, sizeof out_, "%d°C", deg == 0 ? 0 : deg);   // pas de « -0 »
        } else if (tl == TL_TEMP) snprintf(out_, sizeof out_, "--°C");
    }
    bool name = tl == TL_NAME || (tl == TL_AUTO && homeClock && !out_[0]);
    if (dirty(0, Hash().str(t).str(out_).add(page).add(tl).add(name).str(s->carName).h)) {
        restore(rl);
        out.setClip(rl);
        if (t[0]) out.text(rl.x + 10, rl.y + 14, t, F30, TXT);
        else if (out_[0]) out.text(rl.x + 10, rl.y + 14, out_, F30, m->outValid && m->outTemp <= 3 ? BLUE : (m->outValid ? TXT : MUTED));
        else if (name) out.textFit(rl.x + 10, rl.y + 17, rl.w - 14, s->carName, F22, MUTED);
        out.resetClip();
    }

    // rampe de passage de rapport
    const int N = 15;
    Rect rc(top.cx() - 270, top.y, 540, top.h);
    int warn = s->shiftRpm > s->warnOffset ? s->shiftRpm - s->warnOffset : s->shiftRpm;
    int start = s->shiftRpm > 2200 ? s->shiftRpm - 2200 : 0;
    int rpm = v->rpmValid ? v->rpm : 0;
    int lit = rpm <= start ? 0 : (rpm - start) * N / (s->shiftRpm - start + 1) + 1;
    if (lit > N) lit = N;
    int level = rpm >= s->redlineRpm ? 3 : (rpm >= s->shiftRpm ? 2 : (rpm >= warn ? 1 : 0));
    bool flash = (level >= 2) && ((now / (level == 3 ? 60 : 140)) & 1);
    char warning[64] = "";
    if (assist.handbrakeAlert) snprintf(warning, sizeof warning, "Frein à main serré");
    else if (assist.doorAlert) {
        for (int i = 0; i < OPENING_COUNT; i++)
            if (v->open[i]) { snprintf(warning, sizeof warning, "En roulant : %s", OPEN_NAMES[i]); break; }
    } else if (assist.beltAlert) snprintf(warning, sizeof warning, "Ceinture non bouclée");
    if (warning[0]) {
        bool bright = (now / 450) & 1;
        if (dirty(1, Hash().str(warning).add(bright).h)) {
            restore(rc);
            int w = textWidth(warning, F30) + 56;
            Rect pill(top.cx() - w / 2, top.y + 4, w, 40);
            out.roundRect(pill, 20, RED, bright ? 255 : 90);
            out.text(top.cx(), pill.y + 9, warning, F30, TXT, CENTER);
        }
    } else if (m->volume >= 0 && (int32_t)(now - volumeUntil) < 0) {
        if (dirty(1, Hash().add(m->volume).add(m->volumeMax).add(0x766f6cu).h)) {
            restore(rc);
            Rect pill(top.cx() - 260, top.y + 4, 520, 40);
            out.roundRect(pill, 20, accent, 45);
            out.roundFrame(pill, 20, 2, accent);
            char n[8];
            snprintf(n, sizeof n, "%d", m->volume);
            out.text(pill.x + 22, pill.y + 9, "Volume", F30, TXT);
            out.text(pill.right() - 20, pill.y + 9, n, F30, TXT, RIGHT);
            Rect bar(pill.x + 140, pill.y + 15, pill.w - 140 - 74, 10);
            out.roundRect(bar, 5, TRACK);
            int fill = bar.w * m->volume / m->volumeMax;
            if (fill > 0) out.roundRect(Rect(bar.x, bar.y, fill < 10 ? 10 : fill, bar.h), 5, accent);
        }
    } else if (toast[0]) {
        if (dirty(1, Hash().str(toast).add(toastCol).h)) {
            restore(rc);
            int w = textWidth(toast, F30) + 56;
            Rect pill(top.cx() - w / 2, top.y + 4, w, 40);
            out.roundRect(pill, 20, toastCol, 60);
            out.roundFrame(pill, 20, 2, toastCol);
            out.text(top.cx(), pill.y + 9, toast, F30, TXT, CENTER);
        }
    } else if (!s->shiftLights) {
        if (dirty(1, 0x6f6666u)) restore(rc);
    } else if (dirty(1, Hash().add(lit).add(level).add(flash).h)) {
        restore(rc);
        for (int i = 0; i < N; i++) {
            int rpmAt = start + (s->shiftRpm - start) * i / N;
            Color on = rpmAt >= warn ? RED : (rpmAt >= warn - 600 ? AMBER : GREEN);
            if (level >= 2) on = flash ? rgb(255, 255, 255) : RED;
            Rect seg(rc.x + i * 36 + 2, rc.y + 15, 30, 18);
            out.roundRect(seg, 5, i < lit ? on : TRACK);
        }
    }

    // kilométrage total ; grisé quand la voiture ne parle plus
    // coin droit : réglable (kilométrage, trajet, autonomie, température extérieure ou rien)
    if (v->odometer) odometer = v->odometer;
    // toute la place à droite de la rampe : « km autonomie » est plus long que « km »
    Rect rr(top.cx() + 272, top.y, top.right() - (top.cx() + 272), top.h);
    char km[16] = "---";
    const char* unitTxt = "km";
    bool live = v->canAlive;
    uint8_t tr = s->topRight;
    if (tr == TR_ODOMETER) {
        if (odometer >= 1000) snprintf(km, sizeof km, "%u %03u", (unsigned)(odometer / 1000), (unsigned)(odometer % 1000));
        else if (odometer) snprintf(km, sizeof km, "%u", (unsigned)odometer);
        live = live && odometer;
    } else if (tr == TR_TRIP) {
        snprintf(km, sizeof km, "%.1f", assist.trip.km);
        unitTxt = "km trajet";
    } else if (tr == TR_RANGE) {
        float rg = assist.range();
        if (rg > 0) snprintf(km, sizeof km, "%d", (int)rg);
        unitTxt = "km autonomie";
        live = rg > 0;
    } else if (tr == TR_TEMP) {
        if (m->outValid) snprintf(km, sizeof km, "%d", (int)lroundf(m->outTemp) == 0 ? 0 : (int)lroundf(m->outTemp));
        else snprintf(km, sizeof km, "--");
        unitTxt = "°C";
        live = m->outValid;
    }
    if (dirty(2, Hash().str(km).str(unitTxt).add(live).add(tr).h)) {
        restore(rr);
        if (tr != TR_NONE) {
            out.setClip(rr);
            int unit = textWidth(unitTxt, F16), x = rr.right() - 8 - unit;
            out.text(x, rr.y + 21, unitTxt, F16, MUTED);
            out.text(x - 6 - textWidth(km, F30), rr.y + 10, km, F30, live ? TXT : MUTED);
            out.resetClip();
        }
    }
}

void Ui::drawTellTales() {
    struct T { const uint8_t* icon; bool on; Color col; };
    const T t[] = {
        {ICON_TURNL, turnL && blinkOn, GREEN}, {ICON_POS, v->pos, GREEN},   {ICON_LOW, v->low, GREEN},
        {ICON_HIGH, v->high, BLUE},    {ICON_FOGF, v->fogF, GREEN}, {ICON_FOGR, v->fogR, AMBER},
        {nullptr, v->canAlive, TXT},   {ICON_PARK, v->handbrake, RED}, {ICON_BRAKE, v->brake, RED},
        {ICON_DOOR, v->anyOpen(), RED},
        {ICON_TEMP, assist.cold || (v->coolantValid && v->coolant > s->hotTemp), assist.cold ? BLUE : RED},
        {ICON_TURNR, turnR && blinkOn, GREEN}};
    const int n = sizeof(t) / sizeof(t[0]);
    Hash h;
    for (const T& i : t) h.add(i.on);
    h.str(gearText(*v)).add(assist.cold).add(assist.upshift);
    if (!dirty(3, h.h)) return;
    restore(bottom);
    out.setClip(bottom);        // le halo ne doit pas déborder : rien ne l'effacerait
    int slot = (bottom.w - 16) / n;
    for (int i = 0; i < n; i++) {
        int x = bottom.x + 8 + i * slot + slot / 2;
        if (t[i].icon) {
            if (t[i].on) out.glow(x, bottom.y + 27, 34, t[i].col, 60);
            out.alphaMap(x - ICON_W / 2, bottom.y + 7, ICON_W, ICON_H, t[i].icon, t[i].on ? t[i].col : DIM);
        } else {
            Color c = v->reverse ? AMBER : (v->neutral ? GREEN : (v->canAlive ? TXT : DIM));
            if (assist.upshift) {                          // flèche « rapport supérieur »
                c = GREEN;
                out.line(x + 27, bottom.y + 28, x + 33, bottom.y + 19, 3, GREEN);
                out.line(x + 33, bottom.y + 19, x + 39, bottom.y + 28, 3, GREEN);
                out.line(x + 27, bottom.y + 37, x + 33, bottom.y + 28, 3, GREEN);
                out.line(x + 33, bottom.y + 28, x + 39, bottom.y + 37, 3, GREEN);
            }
            out.roundFrame(Rect(x - 24, bottom.y + 6, 48, 42), 10, 2, v->canAlive ? c : DIM);
            out.text(x, bottom.y + 15, gearText(*v), F30, c, CENTER);
        }
    }
    out.resetClip();
}

// Les quatre valeurs du résumé de trajet ; unit pointe sur une chaîne constante
static void tripText(const Trip& t, int i, char* label, size_t ln, char* value, size_t vn, const char*& unit) {
    static const char* const LABELS[4] = {"Durée du trajet", "Distance", "Vitesse moyenne", "Vitesse maximale"};
    static const char* const UNITS[4] = {"", "km", "km/h", "km/h"};
    if (i == 3 && t.consumption() > 0) {       // la consommation, quand elle est connue, remplace la vitesse maximale
        snprintf(label, ln, "Consommation moyenne");
        unit = "L/100";
        snprintf(value, vn, "%.1f", t.consumption());
        return;
    }
    snprintf(label, ln, "%s", LABELS[i]);
    unit = UNITS[i];
    if (i == 0) {
        if (t.seconds >= 3600) snprintf(value, vn, "%u h %02u", (unsigned)(t.seconds / 3600), (unsigned)(t.seconds / 60 % 60));
        else snprintf(value, vn, "%u min", (unsigned)(t.seconds / 60));
    } else if (i == 1) snprintf(value, vn, "%.1f", t.km);
    else snprintf(value, vn, "%d", (int)((i == 2 ? t.average() : t.maxKmh) + 0.5f));
}

// ------------------------------------------------------------------ carburant
void Ui::fuelLayout(Rect& level, Rect& inst, Rect& trip, Rect& chart) const {
    int chartH = 118, top = mid.y + 4, h = mid.h - 8 - chartH - 8, w = (mid.w - 12 - 16) / 3;
    level = Rect(mid.x + 6, top, w, h);
    inst = Rect(level.right() + 8, top, w, h);
    trip = Rect(inst.right() + 8, top, mid.right() - 6 - inst.right() - 8, h);
    chart = Rect(mid.x + 6, top + h + 8, mid.w - 12, chartH);
}

void Ui::drawFuelPage() {
    Rect lv, in, tr, ch;
    fuelLayout(lv, in, tr, ch);
    char a[24], b[48];
    // grand chiffre + unité : plus petit s'il ne tient pas dans la case
    auto big = [&](const Rect& r, const char* value, const char* unit, Color col) {
        int room = r.w - 40, w = textWidth(value, N130), y = r.y + 56;
        if (w + 10 + textWidth(unit, F30) <= room) {             // chiffre et unité côte à côte
            out.text(r.x + 20 + w + 10, y + N130.capH - F30.capH, unit, F30, MUTED);
            out.text(r.x + 20, y, value, N130, col);
        } else if (w <= room) {                                  // l'unité passe sous le chiffre
            out.text(r.x + 20, y, value, N130, col);
            out.text(r.x + 20 + w, y + N130.capH + 12, unit, F30, MUTED, RIGHT);
        } else {
            int used = out.text(r.x + 20, y + (N130.capH - N64.capH) / 2, value, N64, col);
            out.text(r.x + 30 + used, y + (N130.capH - N64.capH) / 2 + N64.capH - F30.capH, unit, F30, MUTED);
        }
    };

    // réservoir
    int litres = assist.levelValid ? (int)(assist.level + 0.5f) : -1;
    int range = (int)(assist.range() / 10) * 10;
    if (dirty(4, Hash().add(litres).add(assist.levelValid ? assist.levelRaw : -1).add(range).h)) {
        restore(lv);
        out.setClip(lv);
        out.text(lv.x + 20, lv.y + 18, "Carburant", F22, MUTED);
        snprintf(a, sizeof a, litres >= 0 ? "%d" : "--", litres);
        big(lv, a, "L", TXT);
        Color col = litres >= 0 ? fuelColor(assist.level, *s) : DIM;
        bar(out, Rect(lv.x + 20, lv.y + 200, lv.w - 40, 12), litres >= 0 ? assist.level / s->tankL : 0, col);
        snprintf(b, sizeof b, "sur %d L", s->tankL);
        out.text(lv.right() - 20, lv.y + 220, b, F16, MUTED, RIGHT);
        if (range > 0) snprintf(b, sizeof b, "Autonomie : environ %d km", range);
        else snprintf(b, sizeof b, "Autonomie : après 3 km");
        out.textFit(lv.x + 20, lv.bottom() - 40, lv.w - 40, b, F22, range > 0 ? TXT : MUTED);
        out.resetClip();
    }

    // consommation instantanée
    int q = assist.flowValid ? (int)((assist.moving ? assist.l100 : assist.flowLh) * 10) : -1;
    int flowQ = assist.flowValid ? (int)(assist.flowLh * 10) : -1;
    if (dirty(5, Hash().add(q).add(assist.moving).add(flowQ).h)) {
        restore(in);
        out.setClip(in);
        out.textFit(in.x + 20, in.y + 18, in.w - 40, assist.moving ? "Conso instantanée" : "Débit (à l'arrêt)", F22, MUTED);
        if (q >= 0) snprintf(a, sizeof a, "%.1f", q / 10.0f);
        else snprintf(a, sizeof a, "--");
        Color col = !assist.moving || q < 0 ? TXT : (assist.l100 > 15 ? RED : (assist.l100 > 9 ? AMBER : GREEN));
        big(in, a, assist.moving ? "L/100" : "L/h", col);
        if (flowQ >= 0) {
            snprintf(b, sizeof b, "Débit : %.1f L/h", flowQ / 10.0f);
            out.text(in.x + 20, in.bottom() - 40, b, F22, MUTED);
        }
        out.resetClip();
    }

    // trajet
    const Trip& t = assist.trip;
    int tl = (int)(t.litres * 100), tc = (int)(t.consumption() * 10), tk = (int)(t.km * 10);
    int ta = (int)(assist.totalConsumption() * 10);
    if (dirty(6, Hash().add(tl).add(tc).add(tk).add(ta).h)) {
        restore(tr);
        out.setClip(tr);
        out.text(tr.x + 20, tr.y + 18, "Ce trajet", F22, MUTED);
        const char* labels[4] = {"Consommé", "Moyenne", "Distance", "Moyenne depuis remise à zéro"};
        char values[4][24];
        snprintf(values[0], 24, "%.2f L", t.litres);
        if (tc > 0) snprintf(values[1], 24, "%.1f L/100", tc / 10.0f);
        else snprintf(values[1], 24, "--");
        snprintf(values[2], 24, "%.1f km", t.km);
        if (ta > 0) snprintf(values[3], 24, "%.1f L/100", ta / 10.0f);
        else snprintf(values[3], 24, "--");
        int step = (tr.h - 62) / 4;
        for (int i = 0; i < 4; i++) {
            int y = tr.y + 56 + i * step;
            out.textFit(tr.x + 20, y, tr.w - 40, labels[i], F16, MUTED);
            out.textFit(tr.x + 20, y + 22, tr.w - 40, values[i], F30, TXT);
        }
        out.resetClip();
    }

    // historique : 5 minutes, une barre toutes les 5 s
    if (dirty(7, Hash().add(assist.historyVersion).h)) {
        restore(ch);
        out.setClip(ch);
        out.text(ch.x + 20, ch.y + 12, "5 dernières minutes", F16, MUTED);
        out.text(ch.right() - 20, ch.y + 12, "L/100 (gris : à l'arrêt, L/h)", F16, DIM, RIGHT);
        Rect plot(ch.x + 20, ch.y + 36, ch.w - 40, ch.h - 48);
        for (int k = 1; k <= 2; k++) {                          // repères 10 et 20 L/100
            int y = plot.bottom() - plot.h * k * 10 / 25;
            out.fill(Rect(plot.x, y, plot.w, 1), TRACK);
        }
        int n = Assist::HISTORY, bw = plot.w / n;
        for (int i = 0; i < assist.historyCount; i++) {
            float val = assist.history[assist.historyCount - 1 - i];
            bool idle = val < 0;
            float x = idle ? -val * 2.5f : val;                 // à l'arrêt : 1 L/h ≈ 2,5 L/100 de hauteur
            int hh = (int)(plot.h * (x > 25 ? 1 : x / 25));
            if (hh < 2) hh = 2;
            Color col = idle ? DIM : (val > 15 ? RED : (val > 9 ? AMBER : GREEN));
            out.fill(Rect(plot.right() - (i + 1) * bw + 1, plot.bottom() - hh, bw - 2, hh), col);
        }
        out.resetClip();
    }
}

// ------------------------------------------------------------------ accueil
void Ui::drawHome() {
    int leftW = mid.w - 470;
    Rect clk(mid.x + 4, mid.y + 4, leftW, mid.h - 108);
    Hash h;
    h.add(m->clockValid).add(m->hour).add(m->minute).add(m->day).add(m->connected);
    if (dirty(4, h.h)) {
        restore(clk);
        char t[8] = "--:--";
        if (m->clockValid) snprintf(t, sizeof t, "%02d:%02d", m->hour, m->minute);
        int yy = clk.y + (clk.h - N200.capH - 52) / 2;
        out.text(clk.cx(), yy, t, N200, TXT, CENTER);
        char d[64] = "";
        if (m->day > 0 && m->month > 0 && m->month <= 12)
            snprintf(d, sizeof d, "%s %d %s", DAYS[m->weekday % 7], m->day, MONTHS[m->month]);
        else if (!m->clockValid)
            snprintf(d, sizeof d, m->connected ? "Synchronisation de l'heure…" : "Heure fournie par l'iPhone");
        out.text(clk.cx(), yy + N200.capH + 30, d, F30, m->day ? accent : MUTED, CENTER);
    }

    Rect mc(mid.x + mid.w - 460, mid.y + 4, 452, mid.h - 108);
    Rect info(mc.x + 2, mc.y + 2, mc.w - 4, mc.h - 78);
    if (dirty(5, Hash().str(m->title).str(m->artist).str(m->app).add(m->playing).add(m->connected).h)) {
        restore(info);
        out.setClip(info);
        const char* state = !m->connected ? "iPHONE NON CONNECTÉ" : (m->title[0] ? (m->playing ? "EN LECTURE" : "EN PAUSE") : "CONNECTÉ");
        out.disc(mc.x + 30, mc.y + 32, 6, m->playing ? GREEN : MUTED);
        out.text(mc.x + 46, mc.y + 25, state, F16, m->playing ? GREEN : MUTED);
        out.textFit(mc.right() - 24, mc.y + 25, 190, m->app, F16, MUTED, RIGHT);
        if (m->title[0]) {
            // titre sur deux lignes si nécessaire
            int maxW = mc.w - 48;
            int y = mc.y + 72;
            if (textWidth(m->title, F44) <= maxW) {
                out.text(mc.x + 24, y, m->title, F44, TXT);
                y += 56;
            } else {
                char first[96];
                strncpy(first, m->title, sizeof first - 1);
                first[sizeof first - 1] = 0;
                char* cut = nullptr;
                for (char* p = first; *p; p++)
                    if (*p == ' ') {
                        *p = 0;
                        bool fits = textWidth(first, F44) <= maxW;
                        *p = ' ';
                        if (!fits) break;
                        cut = p;
                    }
                if (cut) {
                    *cut = 0;
                    out.textFit(mc.x + 24, y, maxW, first, F44, TXT);
                    out.textFit(mc.x + 24, y + 50, maxW, m->title + (cut - first) + 1, F44, TXT);
                    y += 106;
                } else {
                    out.textFit(mc.x + 24, y, maxW, m->title, F44, TXT);
                    y += 56;
                }
            }
            out.textFit(mc.x + 24, y + 4, maxW, m->artist, F30, accent);
        } else {
            out.text(mc.cx(), mc.y + 100, m->connected ? "Aucune lecture" : "Bluetooth de l'iPhone :", F30, MUTED, CENTER);
            if (!m->connected) out.text(mc.cx(), mc.y + 142, "Laguna Cockpit", F44, TXT, CENTER);
        }
        out.resetClip();
    }
    Rect pr(mc.x + 2, mc.bottom() - 74, mc.w - 4, 70);
    if (dirty(6, Hash().add((int)m->elapsed).add((int)m->duration).add(m->title[0] != 0).h)) {
        restore(pr);
        if (m->title[0] && m->duration > 0) {
            bar(out, Rect(mc.x + 24, pr.y + 12, mc.w - 48, 8), m->elapsed / m->duration, accent);
            char a[12], b[12];
            fmtTime(a, sizeof a, m->elapsed);
            fmtTime(b, sizeof b, m->duration);
            out.text(mc.x + 24, pr.y + 34, a, F22, MUTED);
            out.text(mc.right() - 24, pr.y + 34, b, F22, MUTED, RIGHT);
        }
    }

    // quatre indicateurs en bas
    const uint8_t* ids = s->homeSlots;
    int w = (mid.w - 40) / 4;
    for (int i = 0; i < 4; i++) {
        Rect r(mid.x + 8 + i * (w + 8), mid.bottom() - 92, w, 90);
        Reading rd = readSensor(ids[i], *v, *m, *s, assist, accent);
        char label[40];
        Color col = TXT;
        if (ids[i] == S_CRUISE) cruiseText(*v, label, sizeof label, col);
        else snprintf(label, sizeof label, "%s", sensorName(ids[i], *s));
        if (assist.showTrip) {
            col = TXT;
            tripText(assist.trip, i, label, sizeof label, rd.value, sizeof rd.value, rd.unit);
        }
        if (!dirty(7 + i, Hash().str(rd.value).str(label).add(col).add(ids[i]).h)) continue;
        if (ids[i] == S_NONE && !assist.showTrip) { restore(r); continue; }
        restore(r);
        out.textFit(r.x + 16, r.y + 14, r.w - 28, label, F16, MUTED);
        int used = out.text(r.x + 16, r.y + 42, rd.value, F44, ids[i] == S_CRUISE && !assist.showTrip ? col : TXT);
        out.text(r.x + 22 + used, r.y + 54, rd.unit, F16, MUTED);
    }
}

// ------------------------------------------------------------------ conduite
void Ui::drawSlot(int slot, const Rect& r, uint8_t sensor) {
    Reading rd = readSensor(sensor, *v, *m, *s, assist, accent);
    const char* name = sensorName(sensor, *s);
    char label[40];
    snprintf(label, sizeof label, "%s", name);
    Color col = TXT;
    if (sensor == S_CRUISE) cruiseText(*v, label, sizeof label, col);
    int frac = rd.frac < 0 ? -1 : (int)(rd.frac * 200);
    int steer = sensor == S_STEERING && v->steeringValid ? (int)v->steering : 0;
    if (!dirty(slot, Hash().str(rd.value).str(label).add(frac).add(col).add(rd.col).add(sensor).add(steer).h)) return;
    restore(r);
    if (sensor == S_NONE) return;
    out.setClip(r);                         // jamais en dehors de la case
    out.textFit(r.x + 18, r.y + 16, r.w - 36, label, F16, MUTED);
    const Font& f = sensor == S_MEDIA ? F22 : (r.h >= 112 ? N64 : F44);
    int vy = r.y + 42;
    if (sensor == S_MEDIA) {
        out.textFit(r.x + 18, vy + 8, r.w - 36, rd.value, f, TXT);
    } else {
        // N64 ne contient que des chiffres : repli sur F44 pour le texte
        bool numeric = strspn(rd.value, " 0123456789:-.,/") == strlen(rd.value);
        const Font* pf = numeric ? &f : &F44;
        if (textWidth(rd.value, *pf) + 8 + textWidth(rd.unit, F22) > r.w - 36) pf = &F44;   // trop large : plus petit
        const Font& vf = *pf;
        int used = out.text(r.x + 18, vy, rd.value, vf, sensor == S_CRUISE ? col : TXT);
        out.text(r.x + 26 + used, vy + vf.capH - F22.capH, rd.unit, F22, MUTED);
    }
    Rect br(r.x + 18, r.bottom() - 18, r.w - 36, 7);
    if (sensor == S_STEERING) {
        out.roundRect(br, 3, TRACK);
        float k = v->steeringValid ? v->steering / 450.0f : 0;
        k = k > 1 ? 1 : (k < -1 ? -1 : k);
        out.disc(br.cx() + k * (br.w / 2 - 8), br.y + 3.5f, 8, accent);
    } else if (rd.frac >= 0) {
        bar(out, br, rd.frac, rd.col);
    }
    out.resetClip();
}

void Ui::drawDrive() {
    float cx, cy, r;
    tachGeometry(cx, cy, r);
    int h = (mid.h - 24) / 3;
    for (int i = 0; i < 6; i++) {
        int x = i < 3 ? mid.x + 6 : mid.right() - 226;
        drawSlot(4 + i, Rect(x, mid.y + 4 + (i % 3) * (h + 8), 220, h), s->slots[i]);
    }

    // arc et aiguille (restent entre r-24 et r : les chiffres du cadran ne sont pas effacés)
    int rpmQ = (int)(shownRpm / 15);
    bool whole = drawn[buf][10] == 0;               // page ou fond redessinés
    if (dirty(10, Hash().add(rpmQ).add(s->shiftRpm).h)) {
        float rr = rpmQ * 15.0f;
        float a1 = TACH_A0 + TACH_SPAN * (rr > TACH_MAX ? TACH_MAX : rr) / TACH_MAX;
        Color col = rr >= s->shiftRpm ? RED : (rr >= s->shiftRpm - s->warnOffset ? AMBER : accent);

        // zone à refaire : le secteur entre l'ancienne et la nouvelle aiguille, ou tout l'anneau
        float from = TACH_A0 - 2, to = TACH_A0 + TACH_SPAN + 2;
        if (!whole && col == tachColor[buf]) {
            from = (a1 < tachAngle[buf] ? a1 : tachAngle[buf]) - 3;
            to = (a1 > tachAngle[buf] ? a1 : tachAngle[buf]) + 3;
        }
        float bx0 = 1e9f, by0 = 1e9f, bx1 = -1e9f, by1 = -1e9f;
        auto reach = [&](float deg) {
            float c = cosf(deg * 0.0174532925f), sn = sinf(deg * 0.0174532925f);
            for (int side = 0; side < 2; side++) {
                float rad = side ? r + 3 : r - 28;
                float x = cx + c * rad, y = cy + sn * rad;
                if (x < bx0) bx0 = x;
                if (x > bx1) bx1 = x;
                if (y < by0) by0 = y;
                if (y > by1) by1 = y;
            }
        };
        reach(from);
        reach(to);
        for (float q = ceilf(from / 90) * 90; q < to; q += 90) reach(q);
        int left = (int)bx0 - 1, right = (int)bx1 + 2, top = (int)by0 - 1, low = (int)by1 + 2;
        if (low > bottom.y - 4) low = bottom.y - 4;     // ne pas toucher aux témoins
        Rect box(left, top, right - left, low - top);

        // restaure uniquement l'anneau
        auto span = [&](int x0, int x1, int y) {
            if (x0 < box.x) x0 = box.x;
            if (x1 > box.right()) x1 = box.right();
            if (x1 > x0) restore(Rect(x0, y, x1 - x0, 1));
        };
        for (int y = box.y; y < box.bottom(); y++) {
            float dy = y + 0.5f - cy, o = (r + 2) * (r + 2) - dy * dy;
            if (o <= 0) continue;
            int xo = (int)sqrtf(o) + 1;
            float i2 = (r - 27) * (r - 27) - dy * dy;
            int xi = i2 > 0 ? (int)sqrtf(i2) - 1 : 0;
            int x0 = (int)cx - xo, x1 = (int)cx + xo;
            if (xi > 0) {
                span(x0, (int)cx - xi + 1, y);
                span((int)cx + xi, x1 + 1, y);
            } else span(x0, x1 + 1, y);
        }
        out.setClip(box);
        out.arc(cx, cy, r - 24, r, TACH_A0, a1, col);
        float a = a1 * 0.0174532925f;
        out.line(cx + cosf(a) * (r - 22), cy + sinf(a) * (r - 22), cx + cosf(a) * (r - 2), cy + sinf(a) * (r - 2), 6, TXT);
        out.resetClip();
        tachAngle[buf] = a1;
        tachColor[buf] = col;
        drawn[buf][13] = 0;                         // le secteur peut mordre sur la barre de braquage : la refaire
    }

    // vitesse au centre
    int spd = (int)v->speed;
    Rect cr((int)cx - 105, (int)cy - 78, 210, 156);
    if (dirty(11, Hash().add(v->speedValid ? spd : -1).h)) {
        restore(cr);
        char t[8] = "--";
        if (v->speedValid) snprintf(t, sizeof t, "%d", spd);
        out.text((int)cx, (int)cy - 66, t, N130, TXT, CENTER);
        out.text((int)cx, (int)cy + 50, "km/h", F22, MUTED, CENTER);
    }
    Rect rv((int)cx - 80, (int)cy + 82, 160, 40);
    int shown = v->rpmValid ? v->rpm / 10 * 10 : -1;
    if (dirty(12, Hash().add(shown).h)) {
        restore(rv);
        char t[16] = "--";
        if (shown >= 0) snprintf(t, sizeof t, "%d", shown);
        int w = textWidth(t, F30) + 8 + textWidth("tr/min", F16);
        int x = (int)cx - w / 2;
        x += out.text(x, rv.y + 8, t, F30, TXT) + 8;
        out.text(x, rv.y + 19, "tr/min", F16, MUTED);
    }

    // barre de braquage, dans l'ouverture du compte-tours
    Rect st((int)cx - 150, mid.bottom() - 18, 300, 16);
    float angle = v->steeringValid ? v->steering : 0;     // sans donnée : volant au milieu
    int q = (int)angle;
    if (dirty(13, Hash().add(q).h)) {
        restore(Rect(st.x, st.y - 2, st.w, st.h + 4));    // le curseur dépasse de la barre
        out.roundRect(Rect(st.x, st.y + 6, st.w, 5), 2, TRACK);
        out.fill(Rect((int)cx - 1, st.y + 2, 2, 13), MUTED);
        {
            float k = angle / 450.0f;
            k = k > 1 ? 1 : (k < -1 ? -1 : k);
            int px = (int)(k * (st.w / 2 - 10));
            if (px >= 0) out.fill(Rect((int)cx, st.y + 6, px, 5), accent);
            else out.fill(Rect((int)cx + px, st.y + 6, -px, 5), accent);
            out.disc(cx + px, st.y + 8.5f, 8, accent);
        }
    }
}

// ------------------------------------------------------------------ 3D
// Compose l'image voulue : d'abord le décor et la voiture éteinte (gardés dans dry), puis les calques de lumière.
// Sans vue pré-calculée (view < 0 : plusieurs ouvrants), la voiture est rendue en 3D, lumières comprises.
void Ui::buildStill(const Rect& r, int view) {
    int ox = r.x + r.w / 2, oy = r.y + (int)(r.h * 0.52f);
    // zone plus basse que la vue (pop-ups) : la voiture est centrée en hauteur pour ne pas être rognée
    if (view >= 0 && r.h < SPRITE_VH) oy = r.y + (r.h - spriteBody(view).h) / 2 - spriteBody(view).y;
    carNom = Rect(ox - SPRITE_OX, oy - SPRITE_OY, SPRITE_VW, SPRITE_VH);
    int open = 0;
    for (int i = 0; i < OPENING_COUNT; i++) open |= (pose.open[i] > 0.5f) << i;
    Hash h;
    h.add(view).add(pose.stand).add(accent).add(r.x).add(r.y).add(r.w).add(r.h).add(open)
     .add(pose.pos).add(pose.low).add(pose.high).add(pose.fogF).add(pose.reverse);     // ceux-là éclairent le sol
    if (view < 0) h.add(pose.brake).add(pose.turnL).add(pose.turnR).add(pose.fogR);
    bool fresh = (h.h | 1) != baseKey;
    if (fresh) {
        baseKey = h.h | 1;
        baseSerial++;
        memset(carMask, 0, r.w * r.h);
        restore(r);
        Rect box = r, only = r;
        if (view >= 0) {
            CarPose ground = pose;
            ground.parts = CarPose::GROUND;
            renderer->mask = nullptr;
            renderer->frameAs = &carNom;
            renderer->render(out, only, ground, cam, bg.px, accent, 1, &box);
            renderer->frameAs = nullptr;
            spriteDrawBody(view, out.px, SCREEN_W, ox, oy, r, carMask);
        } else {
            renderer->mask = carMask;
            traceEvent("rendu 3D complet");
            renderer->render(out, r, pose, cam, bg.px, accent, 1, &box);
            renderer->mask = nullptr;
        }
        for (int y = 0; y < r.h; y++) memcpy(dry + y * r.w, out.px + (r.y + y) * SCREEN_W + r.x, r.w * sizeof(Color));
        // zone que les calques de cette vue peuvent toucher
        int x0 = r.right(), y0 = r.bottom(), x1 = r.x, y1 = r.y;
        for (int l = 0; view >= 0 && l < SL_COUNT; l++) {
            const SpriteImage& s = spriteLayer(view, l);
            if (!s.w) continue;
            if (ox + s.x < x0) x0 = ox + s.x;
            if (oy + s.y < y0) y0 = oy + s.y;
            if (ox + s.x + s.w > x1) x1 = ox + s.x + s.w;
            if (oy + s.y + s.h > y1) y1 = oy + s.y + s.h;
        }
        if (x0 < r.x) x0 = r.x;
        if (y0 < r.y) y0 = r.y;
        if (x1 > r.right()) x1 = r.right();
        if (y1 > r.bottom()) y1 = r.bottom();
        lampsRect = x1 > x0 && y1 > y0 ? Rect(x0, y0, x1 - x0, y1 - y0) : Rect(r.x, r.y, 0, 0);
    }
    Rect c = fresh ? r : lampsRect;
    for (int y = c.y; y < c.bottom(); y++)
        memcpy(still + (y - r.y) * r.w + (c.x - r.x), dry + (y - r.y) * r.w + (c.x - r.x), c.w * sizeof(Color));
    if (view >= 0) {
        int layers[SL_COUNT];
        int n = spriteLayers(pose, layers);
        for (int i = 0; i < n; i++) spriteDrawLayer(view, layers[i], still, r.w, ox - r.x, oy - r.y, Rect(0, 0, r.w, r.h));
    }
    stillRect = r;
}

static void convexFill(Canvas& c, const float* xs, const float* ys, int n, Color col, const Rect& clip);

void Ui::startAnim(int id, bool back) {
    static const char* names[] = {"anim porte AVG", "anim porte AVD", "anim porte ARG", "anim porte ARD", "anim coffre",
                                  "anim vue arrière", "anim marche AR", "anim phares"};
    traceEvent(names[id]);
    if (anim == id && animBack != back) {                       // demi-tour : on repart d'où l'on est
        animStart = now - (uint32_t)((1.0f - animProgress()) * ANIM_MS[id]);
    } else animStart = now;
    anim = id;
    animBack = back;
}

float Ui::animProgress() const {
    float p = anim < 0 ? 1 : (now - animStart) / (float)ANIM_MS[anim];
    return p > 1 ? 1 : p;
}

// Une image de l'animation : fond, plateau, voiture pré-rendue, puis les feux allumés en halos
void Ui::drawAnimFrame(int slot, const Rect& r) {
    float p = animProgress();
    int n = ANIM_FRAMES[anim], f = (int)((animBack ? 1 - p : p) * (n - 1) + 0.5f);
    float t = f / (float)(n - 1);
    uint32_t lamps = pose.brake | pose.turnL << 1 | pose.turnR << 2 | pose.low << 3 | pose.pos << 4;
    if (!dirty(slot, Hash().add(anim).add(f).add(lamps).add(pose.stand).add(accent).h)) return;

    int ox = r.x + r.w / 2, oy = r.y + (int)(r.h * 0.52f);
    if (r.h < SPRITE_VH) oy = r.y + (r.h - spriteBody(animTarget(anim)).h) / 2 - spriteBody(animTarget(anim)).y;
    carNom = Rect(ox - SPRITE_OX, oy - SPRITE_OY, SPRITE_VW, SPRITE_VH);
    cam = animCamera(anim, t);

    Rect old = animBox[buf].w ? animBox[buf] : r;               // ce que ce tampon montrait
    restore(old);
    dashCount[buf] = 0;
    float xs[32], ys[32];
    auto disc = [&](float radius, Color col, int alpha) {
        for (int k = 0; k < 32; k++) {
            float a = k * 6.2831853f / 32;
            if (!CarRenderer::project(carNom, cam, cosf(a) * radius, sinf(a) * radius, 0, xs[k], ys[k])) return false;
        }
        if (alpha >= 255) convexFill(out, xs, ys, 32, col, r);
        else for (int k = 0; k < 32; k++) out.line(xs[k], ys[k], xs[(k + 1) % 32], ys[(k + 1) % 32], 2, col);
        return true;
    };
    Rect plate;
    if (pose.stand && disc(3.48f, rgb(10, 13, 19), 255)) {
        out.setClip(r);
        disc(3.52f, mix(BG_BOT, accent, 40), 128);
        out.resetClip();
        float x0 = 1e9f, y0 = 1e9f, x1 = -1e9f, y1 = -1e9f;
        for (int k = 0; k < 32; k++) {
            if (xs[k] < x0) x0 = xs[k];
            if (xs[k] > x1) x1 = xs[k];
            if (ys[k] < y0) y0 = ys[k];
            if (ys[k] > y1) y1 = ys[k];
        }
        plate = Rect((int)x0 - 2, (int)y0 - 2, (int)(x1 - x0) + 5, (int)(y1 - y0) + 5);
    }
    Rect box = animDraw(anim, f, out.px, SCREEN_W, ox, oy, r);

    // feux allumés pendant l'animation (les calques précis reviennent avec l'image fixe)
    out.setClip(r);
    auto halo = [&](float x, float y, float z, float radius, Color col, int strength) {
        float px, py, qx, qy;
        if (!CarRenderer::project(carNom, cam, x, y, z, px, py)) return;
        float yaw = cam.yaw * 0.0174532925f;
        float facing = (x > 0 ? 0.45f : -0.45f) * sinf(yaw) - (y > 0 ? 1.0f : -1.0f) * cosf(yaw);
        if (facing <= 0.05f) return;
        CarRenderer::project(carNom, cam, x, y, z + radius, qx, qy);
        out.glow(px, py, fabsf(qy - py), col, (int)(strength * (facing > 0.6f ? 1.0f : facing / 0.6f)));
    };
    for (int side = -1; side <= 1; side += 2) {
        if (anim != AN_LIGHTS && (pose.low || pose.pos)) halo(side * 0.70f, 2.46f, 0.75f, pose.low ? 0.42f : 0.2f, rgb(200, 220, 255), 170);
        if (pose.brake || pose.pos || pose.low) halo(side * 0.78f, -2.60f, 1.00f, pose.brake ? 0.46f : 0.26f, RED, pose.brake ? 130 : 80);
        if (side < 0 ? pose.turnL : pose.turnR) {
            halo(side * 0.86f, 2.26f, 0.75f, 0.42f, AMBER, 220);
            halo(side * 0.86f, -2.52f, 1.00f, 0.42f, AMBER, 220);
        }
    }
    out.resetClip();

    // à effacer la prochaine fois : la voiture, le plateau et une marge pour les halos
    Rect used = box.w ? box : r;
    if (plate.w) {
        int x1 = used.right() > plate.right() ? used.right() : plate.right(), y1 = used.bottom() > plate.bottom() ? used.bottom() : plate.bottom();
        if (plate.x < used.x) used.x = plate.x;
        if (plate.y < used.y) used.y = plate.y;
        used.w = x1 - used.x;
        used.h = y1 - used.y;
    }
    int x0 = used.x - 50 > r.x ? used.x - 50 : r.x, y0 = used.y - 50 > r.y ? used.y - 50 : r.y;
    int x1 = used.right() + 50 < r.right() ? used.right() + 50 : r.right(), y1 = used.bottom() + 50 < r.bottom() ? used.bottom() + 50 : r.bottom();
    animBox[buf] = Rect(x0, y0, x1 - x0, y1 - y0);

    bufBase[buf] = 0;                                           // l'image fixe suivante sera recopiée en entier
    carBufVersion[buf] = 0;
    carDrawnKey = 0;
    carBox[buf] = r;
}

void Ui::drawCar(int slot, const Rect& r, bool alert) {
    for (int i = 0; i < OPENING_COUNT; i++) pose.open[i] = v->open[i] ? 1.0f : 0.0f;
    pose.pos = v->pos; pose.low = v->low; pose.high = v->high; pose.fogF = v->fogF; pose.fogR = v->fogR;
    pose.brake = v->brake; pose.reverse = v->reverse;
    pose.turnL = turnL && blinkOn; pose.turnR = turnR && blinkOn;

    // en roulant : plus de plateau (avec un délai à l'arrêt, pour ne pas changer d'image à chaque feu rouge)
    bool canDrive = !alert && v->canAlive && v->speedValid && !v->anyOpen() && !v->reverse;
    if (canDrive && v->speed >= 3) { driving = true; movedAt = now; }
    else if (!canDrive || now - movedAt > 4000) driving = false;
    pose.stand = alert || !driving;
    // au-delà du seuil réglé : vue 3/4 arrière (retour 8 km/h plus bas, pour ne pas osciller)
    if (!driving || !s->rearViewKmh || v->speed < s->rearViewKmh - 8) rearView = false;
    else if (v->speed >= s->rearViewKmh) rearView = true;

    // choix de la vue : changement immédiat, sans mouvement de caméra
    const bool* o = v->open;
    int count = 0, first = 0;
    for (int i = OPENING_COUNT - 1; i >= 0; i--) if (o[i]) { count++; first = i; }
    int view = -1;
    if (!count) view = v->reverse ? SV_REVERSE : (rearView && !alert ? SV_REAR : SV_FRONT);
    else if (count == 1 && first == TRUNK_OPEN) view = SV_TRUNK;
    else if (count == 1 && first <= DOOR_RR) view = SV_DOOR_FL + first;
    // changement de vue : animé quand une animation relie les deux vues (toujours à partir de la vue avant)
    if (shownView == -2) shownView = alert ? SV_FRONT : view;
    if (view != shownView) {
        int next = -1;
        bool back = false;
        for (int i = 0; i < AN_LIGHTS && next < 0; i++) {
            if (shownView == SV_FRONT && view == animTarget(i)) next = i;
            else if (view == SV_FRONT && shownView == animTarget(i)) { next = i; back = true; }
        }
        if (next >= 0) startAnim(next, back);
        else anim = -1;
        shownView = view;
    }
    // phares qui s'allument à l'arrêt : la caméra passe devant
    if (lightsAt != lightsPlayed && now - lightsAt < 1000 && view == SV_FRONT && anim < 0 && !driving &&
        (!alert || overlay == OV_LIGHTS)) {
        startAnim(AN_LIGHTS, false);
        lightsPlayed = lightsAt;
    }
    if (anim == AN_LIGHTS && (driving || !(v->low || v->high))) anim = -1;
    if (anim >= 0 && animProgress() >= 1) anim = -1;
    if (anim >= 0) {
        eraseRoad();
        drawAnimFrame(slot, r);
        return;
    }
    animBox[0] = animBox[1] = Rect();

    if (view >= 0) cam = SPRITE_CAMS[view];
    else {
        bool left = o[DOOR_FL] || o[DOOR_RL], right = o[DOOR_FR] || o[DOOR_RR];
        cam = {0, 66, 15.0f};
        if (count == 1) cam = {205, 34, 10.6f};
        else if (left && !right) cam = {270, 45, 11.8f};
        else if (right && !left) cam = {90, 45, 11.8f};
        if (alert) cam.dist *= 1.18f;
    }

    Hash h;
    for (float a : pose.open) h.add((int)a);
    h.add(view).add(pose.pos).add(pose.low).add(pose.high).add(pose.fogF).add(pose.fogR)
     .add(pose.brake).add(pose.reverse).add(pose.turnL).add(pose.turnR)
     .add(accent).add(r.x).add(r.y).add(r.w).add(r.h).add(pose.stand);
    uint32_t key = h.h | 1;
    if (key != carDrawnKey) {
        carDrawnKey = key;
        carVersion++;
    }
    if (!still || !dry || !carMask || r.w * r.h > ROAD_PIXELS) return;
    if (dirty(slot, Hash().add(carVersion).h)) {
        eraseRoad();
        if (stillVersion != carVersion) {
            buildStill(r, view);
            stillVersion = carVersion;
        }
        // si ce tampon montre déjà le même décor, seule la zone des lumières est à recopier
        Rect c = bufBase[buf] == baseSerial ? lampsRect : r;
        for (int y = c.y; y < c.bottom(); y++)
            memcpy(out.px + y * SCREEN_W + c.x, still + (y - r.y) * r.w + (c.x - r.x), c.w * sizeof(Color));
        bufBase[buf] = baseSerial;
        carBufVersion[buf] = carVersion;
        carBox[buf] = r;
    }
}

// Efface les tirets de route de ce tampon
void Ui::eraseRoad() {
    for (int i = 0; i < dashCount[buf]; i++) {
        const Rect& d = dash[buf][i];
        for (int y = d.y; y < d.bottom(); y++)
            memcpy(out.px + y * SCREEN_W + d.x, still + (y - stillRect.y) * stillRect.w + (d.x - stillRect.x),
                   d.w * sizeof(Color));
        changed = true;
    }
    dashCount[buf] = 0;
}

// Deux lignes en pointillés au sol, dessinées partout où la voiture n'est pas : très peu de pixels à refaire
void Ui::drawRoad() {
    eraseRoad();
    if (anim >= 0 || !s->roadAnim) return;
    if (!driving || !still || stillVersion != carVersion || carBufVersion[buf] != carVersion) return;
    // vitesse apparente bornée : au-delà, les tirets sembleraient reculer
    bool rolling = v->speed >= 1;
    float speed = rolling ? 0.9f + v->speed * 0.055f : 0;
    if (speed > 8.0f) speed = 8.0f;
    const float PERIOD = 2.4f, LEN = 1.2f, HALF = 0.05f;
    roadPos = fmodf(roadPos + speed * (now - lastNow) / 1000.0f, PERIOD);
    const Rect& r = stillRect;
    for (int side = -1; side <= 1; side += 2) {
        for (float y = -7.2f - roadPos; y < 6.5f && dashCount[buf] < DASHES; y += PERIOD) {
            float xs[4], ys[4];
            const float wx[4] = {-HALF, HALF, HALF, -HALF}, wy[4] = {0, 0, LEN, LEN};
            bool ok = true;
            for (int k = 0; k < 4; k++) ok &= CarRenderer::project(carNom, cam, side * 1.75f + wx[k], y + wy[k], 0, xs[k], ys[k]);
            if (!ok) continue;
            float fade = 1.0f - fabsf(y + LEN / 2) / 7.0f;
            if (fade <= 0.05f) continue;
            int alpha = (int)(fade * 330);
            if (alpha > 230) alpha = 230;
            float lo = ys[0], hi = ys[0];
            for (int k = 1; k < 4; k++) { if (ys[k] < lo) lo = ys[k]; if (ys[k] > hi) hi = ys[k]; }
            int y0 = (int)lo > r.y ? (int)lo : r.y, y1 = (int)hi + 1 < r.bottom() ? (int)hi + 1 : r.bottom();
            int bx0 = r.right(), bx1 = r.x;
            for (int py = y0; py < y1; py++) {
                float yy = py + 0.5f, mn = 1e9f, mx = -1e9f;
                for (int k = 0; k < 4; k++) {
                    int j = (k + 1) % 4;
                    if ((ys[k] <= yy) != (ys[j] <= yy)) {
                        float x = xs[k] + (yy - ys[k]) * (xs[j] - xs[k]) / (ys[j] - ys[k]);
                        if (x < mn) mn = x;
                        if (x > mx) mx = x;
                    }
                }
                if (mx <= mn) continue;
                int a = (int)(mn + 0.5f), b = (int)(mx + 0.5f);
                if (a < r.x) a = r.x;
                if (b > r.right()) b = r.right();
                if (b <= a) continue;
                if (a < bx0) bx0 = a;
                if (b > bx1) bx1 = b;
                const uint8_t* m = carMask + (py - r.y) * r.w - r.x;
                Color* o = out.px + py * SCREEN_W;
                for (int x = a; x < b; x++)
                    if (!m[x]) o[x] = mix(o[x], MUTED, alpha);
            }
            if (bx1 > bx0 && y1 > y0) {
                dash[buf][dashCount[buf]++] = Rect(bx0, y0, bx1 - bx0, y1 - y0);
                changed = true;
            }
        }
    }
    // rotation affichée bien plus lente que la vraie, sinon les branches sembleraient tourner à l'envers
    float rev = rolling ? 0.35f + v->speed * 0.012f : 0;
    if (rev > 1.6f) rev = 1.6f;
    drawWheels(rev * 6.2831853f * (now - lastNow) / 1000.0f);
}

// Polygone convexe plein, limité à la zone clip
static void convexFill(Canvas& c, const float* xs, const float* ys, int n, Color col, const Rect& clip) {
    float lo = ys[0], hi = ys[0];
    for (int k = 1; k < n; k++) { if (ys[k] < lo) lo = ys[k]; if (ys[k] > hi) hi = ys[k]; }
    int y0 = (int)lo > clip.y ? (int)lo : clip.y, y1 = (int)hi + 1 < clip.bottom() ? (int)hi + 1 : clip.bottom();
    for (int y = y0; y < y1; y++) {
        float yy = y + 0.5f, mn = 1e9f, mx = -1e9f;
        for (int k = 0; k < n; k++) {
            int j = (k + 1) % n;
            if ((ys[k] <= yy) != (ys[j] <= yy)) {
                float x = xs[k] + (yy - ys[k]) * (xs[j] - xs[k]) / (ys[j] - ys[k]);
                if (x < mn) mn = x;
                if (x > mx) mx = x;
            }
        }
        if (mx <= mn) continue;
        int a = (int)(mn + 0.5f), b = (int)(mx + 0.5f);
        if (a < clip.x) a = clip.x;
        if (b > clip.right()) b = clip.right();
        for (int x = a; x < b; x++) c.px[y * c.w + x] = col;
    }
}

// Repeint les jantes visibles par-dessus l'image fixe, avec les branches tournées
void Ui::drawWheels(float turn) {
    wheelAngle = fmodf(wheelAngle - turn, 6.2831853f);    // le haut de la roue part vers l'avant
    const Rect& r = stillRect;
    float side = sinf(cam.yaw * 3.14159265f / 180.0f) < 0 ? -1.0f : 1.0f;     // côté tourné vers la caméra
    for (int i = 0; i < 4 && dashCount[buf] < DASHES; i++) {
        float cx, cy, cz, rad, width;
        CarRenderer::wheel(i, cx, cy, cz, rad, width);
        if (cx * side < 0) continue;
        float face = cx + side * width * 0.5f;
        float bx0 = 1e9f, bx1 = -1e9f, by0 = 1e9f, by1 = -1e9f;
        // point de la jante à (rayon, angle) projeté à l'écran
        auto at = [&](float radius, float a, float& sx, float& sy) {
            CarRenderer::project(carNom, cam, face, cy + radius * cosf(a), cz + radius * sinf(a), sx, sy);
        };
        auto disc = [&](float radius, Color col) {
            float xs[16], ys[16];
            for (int k = 0; k < 16; k++) at(radius, k * 6.2831853f / 16, xs[k], ys[k]);
            for (int k = 0; k < 16; k++) {
                if (xs[k] < bx0) bx0 = xs[k];
                if (xs[k] > bx1) bx1 = xs[k];
                if (ys[k] < by0) by0 = ys[k];
                if (ys[k] > by1) by1 = ys[k];
            }
            convexFill(out, xs, ys, 16, col, r);
        };
        disc(rad * 0.70f, rgb(150, 154, 160));
        disc(rad * 0.61f, rgb(20, 22, 27));
        for (int k = 0; k < 5; k++) {
            float a = wheelAngle + k * 6.2831853f / 5, xs[4], ys[4];
            at(rad * 0.15f, a - 0.40f, xs[0], ys[0]);
            at(rad * 0.63f, a - 0.16f, xs[1], ys[1]);
            at(rad * 0.63f, a + 0.16f, xs[2], ys[2]);
            at(rad * 0.15f, a + 0.40f, xs[3], ys[3]);
            convexFill(out, xs, ys, 4, rgb(150, 154, 160), r);
        }
        disc(rad * 0.19f, rgb(188, 192, 198));
        int x0 = (int)bx0 - 1, y0 = (int)by0 - 1, x1 = (int)bx1 + 2, y1 = (int)by1 + 2;
        if (x0 < r.x) x0 = r.x;
        if (y0 < r.y) y0 = r.y;
        if (x1 > r.right()) x1 = r.right();
        if (y1 > r.bottom()) y1 = r.bottom();
        if (x1 > x0 && y1 > y0) {
            dash[buf][dashCount[buf]++] = Rect(x0, y0, x1 - x0, y1 - y0);
            changed = true;
        }
    }
}

void Ui::drawCarPage() {
    Rect view(mid.x + 4, mid.y + 4, mid.w - 304, mid.h - 8);
    drawCar(4, view, false);
    drawRoad();

    Rect p(mid.right() - 292, mid.y + 4, 284, mid.h - 8);
    int spd = v->speedValid ? (int)v->speed : -1;
    if (dirty(5, Hash().add(spd).h)) {
        Rect r(p.x + 4, p.y + 4, p.w - 8, 92);
        restore(r);
        char t[8] = "--";
        if (spd >= 0) snprintf(t, sizeof t, "%d", spd);
        int used = out.text(p.x + 24, p.y + 24, t, N64, TXT);
        out.text(p.x + 34 + used, p.y + 24 + N64.capH - F22.capH, "km/h", F22, MUTED);
    }
    char lines[5][2][48];
    Color cols[5];
    snprintf(lines[0][0], 48, "OUVRANTS");
    int count = 0, first = 0;
    for (int i = OPENING_COUNT - 1; i >= 0; i--) if (v->open[i]) { count++; first = i; }
    if (!v->canAlive) { snprintf(lines[0][1], 48, "--"); cols[0] = MUTED; }
    else if (!count) { snprintf(lines[0][1], 48, "Tout est fermé"); cols[0] = GREEN; }
    else if (count == 1) { snprintf(lines[0][1], 48, "%s", OPEN_NAMES[first]); cols[0] = RED; }
    else { snprintf(lines[0][1], 48, "%d ouverts", count); cols[0] = RED; }
    snprintf(lines[1][0], 48, "ÉCLAIRAGE");
    const char* light = v->high ? "Feux de route" : (v->low ? "Feux de croisement" : (v->pos ? "Veilleuses" : "Éteint"));
    snprintf(lines[1][1], 48, "%s", v->canAlive ? light : "--");
    cols[1] = v->high ? BLUE : (v->low || v->pos ? GREEN : MUTED);
    snprintf(lines[2][0], 48, "ANTIBROUILLARDS");
    snprintf(lines[2][1], 48, "%s", v->fogF && v->fogR ? "Avant et arrière" : (v->fogF ? "Avant" : (v->fogR ? "Arrière" : "Éteints")));
    cols[2] = v->fogR ? AMBER : (v->fogF ? GREEN : MUTED);
    snprintf(lines[3][0], 48, "FREINS");
    snprintf(lines[3][1], 48, "%s", v->handbrake ? "Frein à main serré" : (v->brake ? "Pédale enfoncée" : "Libres"));
    cols[3] = v->handbrake || v->brake ? RED : MUTED;
    cruiseText(*v, lines[4][0], 48, cols[4]);
    if (v->cruiseTarget) snprintf(lines[4][1], 48, "%d km/h", v->cruiseTarget);
    else snprintf(lines[4][1], 48, "%s", v->cruise == CR_OFF ? "Désactivé" : "Sans consigne");

    if (assist.showTrip) {          // les ouvrants restent, le reste laisse place au trajet
        for (int i = 0; i < 4; i++) {
            char label[40], value[24];
            const char* unit = "";
            tripText(assist.trip, i, label, sizeof label, value, sizeof value, unit);
            snprintf(lines[i + 1][0], 48, "%s", label);
            snprintf(lines[i + 1][1], 48, "%s %s", value, unit);
            cols[i + 1] = TXT;
        }
    }
    int step = (p.h - 104) / 5;
    for (int i = 0; i < 5; i++) {
        Rect r(p.x + 4, p.y + 98 + i * step, p.w - 8, step);
        if (!dirty(6 + i, Hash().str(lines[i][0]).str(lines[i][1]).add(cols[i]).h)) continue;
        restore(r);
        out.fill(Rect(p.x + 20, r.y, p.w - 40, 1), EDGE);
        out.textFit(p.x + 24, r.y + step / 2 - 22, p.w - 40, lines[i][0], F16, MUTED);
        out.textFit(p.x + 24, r.y + step / 2 + 2, p.w - 40, lines[i][1], F22, cols[i]);
    }
}

void Ui::drawOverlay() {
    Rect title(mid.x, mid.y, mid.w, 52);
    Rect view(mid.cx() - 350, mid.y + 54, 700, mid.h - 56);
    char t[96] = "";
    Color col = accent;
    if (overlay == OV_DOORS) {
        int count = 0, first = 0;
        for (int i = OPENING_COUNT - 1; i >= 0; i--) if (v->open[i]) { count++; first = i; }
        col = count ? RED : GREEN;
        if (!count) snprintf(t, sizeof t, "Tout est fermé");
        else if (count == 1) snprintf(t, sizeof t, "%s %s", OPEN_NAMES[first], first >= HOOD_OPEN ? "ouvert" : "ouverte");
        else snprintf(t, sizeof t, "%d ouvrants ouverts", count);
    } else if (overlay == OV_LIGHTS) {
        col = v->high ? BLUE : GREEN;
        snprintf(t, sizeof t, "%s", v->fogF ? "Antibrouillards avant" : (v->high ? "Feux de route" : "Feux de croisement"));
    } else {
        col = AMBER;
        snprintf(t, sizeof t, "Marche arrière");
    }
    if (dirty(4, Hash().str(t).add(col).h)) {
        restore(title);
        int w = textWidth(t, F30) + 56;
        Rect pill(title.cx() - w / 2, title.y + 6, w, 42);
        out.roundRect(pill, 21, col, 45);
        out.roundFrame(pill, 21, 2, col);
        out.text(title.cx(), pill.y + 10, t, F30, TXT, CENTER);
    }
    drawCar(5, view, true);
}

// ------------------------------------------------------------------ boucle
bool Ui::frame(Color* target, const Color* otherBuf, int bufIndex, const Vehicle& vv, const Media& mm, const Settings& ss, uint32_t t) {
    out.attach(target, SCREEN_W, SCREEN_H);
    buf = bufIndex & 1;
    other = otherBuf;
    v = &vv; m = &mm;
    assist.update(vv, ss, t);
    eff = ss;
    assist.apply(eff);
    s = &eff;
    lastNow = now ? now : t;
    now = t;
    changed = false;
    accent = ss.theme >= THEME_CUSTOM ? rgb(ss.accentR, ss.accentG, ss.accentB) : THEMES[ss.theme % THEME_COUNT];

    float dt = (now - lastNow) / 1000.0f;
    shownRpm = approach(shownRpm, vv.rpmValid ? vv.rpm : 0, dt, 0.07f);

    // clignotants : on suit le signal de la voiture s'il bat à un rythme crédible, sinon on le cadence ici
    bool raw = vv.turnL || vv.turnR, blinking = turnL || turnR;
    if (raw != rawTurn) {
        uint32_t lasted = t - edgeAt;
        followCar = blinking && lasted >= 200 && lasted <= 900;
        rawTurn = raw;
        edgeAt = t;
    } else if (t - edgeAt > 900) followCar = false;
    if (vv.turnL) seenL = t ? t : 1;
    if (vv.turnR) seenR = t ? t : 1;
    turnL = seenL && t - seenL < 900;
    turnR = seenR && t - seenR < 900;
    if ((turnL || turnR) && !blinking) blinkStart = t;
    blinkOn = followCar ? raw : ((t - blinkStart) / 400) % 2 == 0;

    updateOverlay();
    computeLayout();
    uint32_t lk = Hash().add(page).add(overlay).add(s->theme).add(accent).add(s->marginL).add(s->marginR).add(s->marginT)
                      .add(s->marginB).add(s->shiftRpm).add(s->redlineRpm).h | 1;
    if (lk != layoutKey) {
        layoutKey = lk;
        gen++;
        drawBackground();
        carDrawnKey = 0;
        carVersion = 0;
        carBufVersion[0] = carBufVersion[1] = 0;
        stillVersion = 0;
        baseKey = 0;
        shownView = -2;
        anim = -1;
        animBox[0] = animBox[1] = Rect();
    }
    if (bgGen[buf] != gen) {
        bgGen[buf] = gen;
        memcpy(out.px, bg.px, SCREEN_W * SCREEN_H * sizeof(Color));
        memset(drawn[buf], 0, sizeof drawn[buf]);
        carBufVersion[buf] = 0;
        carBox[buf] = Rect();
        dashCount[buf] = 0;
        bufBase[buf] = 0;
        changed = true;
    }

    drawTopBar();
    drawTellTales();
    if (overlay != OV_NONE) drawOverlay();
    else if (page == PAGE_HOME) drawHome();
    else if (page == PAGE_DRIVE) drawDrive();
    else if (page == PAGE_FUEL) drawFuelPage();
    else drawCarPage();
    return changed;
}
