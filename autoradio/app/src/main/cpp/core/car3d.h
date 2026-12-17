// Rendu 3D temps réel de la Laguna II (rastériseur logiciel par bandes, z-buffer).
#pragma once
#include "gfx.h"
#include <stddef.h>
#include <stdint.h>

struct TriRec;

struct CarPose {
    float open[6] = {0, 0, 0, 0, 0, 0};   // AVG, AVD, ARG, ARD, capot, hayon : 0 fermé .. 1 ouvert
    bool pos = false, low = false, high = false, fogF = false, fogR = false;
    bool brake = false, reverse = false, turnL = false, turnR = false;
    bool stand = true;      // plateau sous la voiture (retiré en roulant)
    // appli : la voiture roule (angle des roues en radians, défilement et opacité 0..1 des tirets au sol)
    float wheelAngle = 0, roadPos = 0, road = 0;
    enum { GROUND = 1, CAR = 2 };
    uint8_t parts = GROUND | CAR;   // sol (plateau, ombre, faisceaux) et/ou voiture avec ses halos
};

struct Camera {
    float yaw = 215;    // position : 0 = derrière, 90 = droite, 180 = devant, 270 = gauche
    float pitch = 20;   // élévation en degrés (89 = vue de dessus)
    float dist = 10.5f; // unités modèle
};

class CarRenderer {
public:
    // scratch0/1 : 2 * pixels * sizeof(uint16_t) octets (couleur + profondeur), en RAM interne ;
    // scratch1 sert au second cœur (peut être nul). work : workSize() octets, PSRAM possible.
    void init(void* scratch0, void* scratch1, size_t scratchPixels, void* work);
    static size_t workSize();

    // Si défini : doit exécuter (r->*job)(0,2) et (r->*job)(1,2) en parallèle puis attendre
    typedef void (CarRenderer::*Job)(int first, int step);
    void (*parallel)(CarRenderer* r, Job job) = nullptr;

    // Si non nul pendant un rendu à l'échelle 1 : reçoit 1 là où se trouve la voiture (repère de la zone)
    uint8_t* mask = nullptr;

    // Si non nul : seule cette partie de la vue est redessinée (même cadrage qu'un rendu complet)
    const Rect* only = nullptr;
    // Si non nul : cadrage (point visé et focale) pris sur ce rectangle, alors qu'on dessine dans toute la vue
    const Rect* frameAs = nullptr;

    // Position à l'écran d'un point de la scène, avec la même caméra que render()
    static bool project(const Rect& view, const Camera& cam, float x, float y, float z, float& sx, float& sy);

    // Roue i (0..3) : centre, rayon et largeur dans le repère de la scène
    static void wheel(int i, float& x, float& y, float& z, float& radius, float& width);

    // background : même taille que dst
    void render(Canvas& dst, const Rect& view, const CarPose& pose, const Camera& cam,
                const Color* background, Color accent, int scale = 1,    // scale 2 = demi-résolution
                Rect* drawn = nullptr);   // entrée : ce que dst contient déjà ; sortie : rectangle redessiné

private:
    static const int LIST_MAX = 40000;
    struct PV { int16_t sx, sy; uint16_t iz; uint8_t diff, spec; };
    struct Frame;
    void transform(int first, int step);
    void drawBands(int first, int step, int lane);
    void lanes(int first, int step);
    PV* pv = nullptr;
    TriRec* recs = nullptr;
    uint16_t *span = nullptr, *list = nullptr;
    Frame* frame = nullptr;
    uint16_t* scratch[2] = {nullptr, nullptr};
    size_t bandPx = 0;
};
