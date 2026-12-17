// Interface 1024x600 : pages, témoins, alertes, animation 3D. Aucune dépendance Arduino.
#pragma once
#include "assist.h"
#include "car3d.h"
#include "gfx.h"
#include "model.h"

#define SCREEN_W 1024
#define SCREEN_H 600

class Ui {
public:
    // bg : tampon plein écran. still, dry, mask : ROAD_PIXELS éléments (voiture affichée, sans lumières, silhouette).
    static const int ROAD_PIXELS = 720 * 480;
    void init(Color* bg, CarRenderer* renderer, Color* still, Color* dry, uint8_t* mask);
    // Dessine dans le tampon arrière « buf » (0 ou 1). Retourne true s'il a changé.
    bool frame(Color* target, const Color* other, int buf, const Vehicle& v, const Media& m, const Settings& s, uint32_t now);

    void setPage(Page p) { page = p; }
    Page getPage() const { return page; }
    void buttonPressed();     // bouton volant : ferme l'alerte, sinon page suivante
    void invalidate() { layoutKey = 0; }
    Assist& helper() { return assist; }

private:
    enum Overlay : uint8_t { OV_NONE, OV_DOORS, OV_LIGHTS, OV_REVERSE };
    static const int MAX_W = 24;

    Canvas out, bg;
    const Color* other = nullptr;
    CarRenderer* renderer = nullptr;
    const Vehicle* v = nullptr;
    const Media* m = nullptr;
    const Settings* s = nullptr;
    uint32_t now = 0, lastNow = 0;

    Page page = PAGE_HOME;
    Overlay overlay = OV_NONE;
    bool dismissed = false;
    uint32_t overlayUntil = 0, overlayStart = 0, lastClosed = 0;
    bool wasLow = false, wasFog = false, wasReverse = false;

    float tachAngle[2] = {0, 0};      // ce que chaque tampon affiche (0 : à refaire en entier)
    Color tachColor[2] = {0, 0};
    uint32_t odometer = 0;     // dernier kilométrage reçu (gardé si le CAN se tait)
    // bandeau d'information en haut (ceinture, centralisation)
    char toast[40] = "";
    Color toastCol = 0;
    uint32_t toastUntil = 0;
    int lastBelt = -1, lastLock = -1;
    uint32_t lastReset = UINT32_MAX;
    uint32_t lastVolumeSeq = 0, volumeUntil = 0;
    void updateToast();
    Assist assist;
    Settings eff;              // réglages du moment (zone rouge abaissée moteur froid)

    // disposition
    Rect safe, top, mid, bottom, carRect;
    uint32_t layoutKey = 0, bgGen[2] = {0, 0}, gen = 0;

    // cache des zones par tampon
    uint32_t drawn[2][MAX_W] = {};
    bool changed = false;
    int buf = 0;

    // animation
    float shownRpm = 0;
    CarPose pose;
    Camera cam;
    uint32_t carVersion = 0, carDrawnKey = 0, carBufVersion[2] = {0, 0};
    // clignotants : « actif » maintenu entre deux impulsions, flèches clignotées par l'écran
    uint32_t seenL = 0, seenR = 0, blinkStart = 0;
    bool turnL = false, turnR = false, blinkOn = false, rawTurn = false, followCar = false;
    uint32_t edgeAt = 0;
    Rect carBox[2];
    // route qui défile : image de la voiture sans la route, et zones à effacer dans chaque tampon
    static const int DASHES = 24;       // tirets de route et roues
    Color* still = nullptr;
    uint8_t* carMask = nullptr;
    Color* dry = nullptr;                      // décor et voiture sans les calques de lumière
    Rect stillRect, carNom, lampsRect;         // carNom : cadre de référence de la vue (pour projeter route et roues)
    uint32_t baseKey = 0, baseSerial = 0, bufBase[2] = {0, 0};
    void buildStill(const Rect& r, int view);
    // animation en cours (caméra, ouvrants, phares) ; shownView : vue d'arrivée à l'écran, -2 au premier dessin
    int shownView = -2, anim = -1;
    bool animBack = false;
    uint32_t animStart = 0, lightsAt = 0, lightsPlayed = 0;
    Rect animBox[2];
    void startAnim(int id, bool back);
    float animProgress() const;
    void drawAnimFrame(int slot, const Rect& r);
    uint32_t stillVersion = 0;
    Rect dash[2][DASHES];
    int dashCount[2] = {0, 0};
    float roadPos = 0, wheelAngle = 0;
    bool driving = false, rearView = false;
    uint32_t movedAt = 0;
    void drawWheels(float turn);
    void eraseRoad();
    void drawRoad();             // zone occupée par la voiture dans chaque tampon

    Color accent = 0;

    bool dirty(int slot, uint32_t key);
    void restore(const Rect& r);
    void computeLayout();
    void updateOverlay();
    void drawBackground();
    void drawTopBar();
    void drawTellTales();
    void drawHome();
    void drawDrive();
    void drawCarPage();
    void drawFuelPage();
    void fuelLayout(Rect& level, Rect& now, Rect& trip, Rect& chart) const;
    void drawOverlay();
    void drawCar(int slot, const Rect& r, bool alert);
    void drawSlot(int slot, const Rect& r, uint8_t sensor);
    void tachGeometry(float& cx, float& cy, float& r) const;
};

const char* sensorName(uint8_t sensor, const Settings& s);
