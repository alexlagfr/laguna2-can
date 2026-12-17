// Animations de la voiture (caméra, ouvrants, phares) pré-calculées sur PC en demi-résolution.
#pragma once
#include "sprites.h"
#include <math.h>

enum Anim { AN_DOOR_FL, AN_DOOR_FR, AN_DOOR_RL, AN_DOOR_RR, AN_TRUNK, AN_REAR, AN_REVERSE, AN_LIGHTS, AN_COUNT };

static const int ANIM_FRAMES[AN_COUNT] = {16, 16, 16, 16, 16, 20, 20, 48};
static const int ANIM_MS[AN_COUNT] = {700, 700, 700, 700, 700, 900, 900, 3600};

inline float animEase(float t) { return t <= 0 ? 0 : (t >= 1 ? 1 : t * t * (3 - 2 * t)); }
inline Camera animBlend(const Camera& a, const Camera& b, float k) {
    float d = fmodf(b.yaw - a.yaw + 540.0f, 360.0f) - 180.0f;      // par le plus court
    return {a.yaw + d * k, a.pitch + (b.pitch - a.pitch) * k, a.dist + (b.dist - a.dist) * k};
}
// Vue d'arrivée d'une animation (elle part toujours de la vue avant)
inline int animTarget(int anim) {
    static const int T[AN_COUNT] = {SV_DOOR_FL, SV_DOOR_FR, SV_DOOR_RL, SV_DOOR_RR, SV_TRUNK, SV_REAR, SV_REVERSE, SV_FRONT};
    return T[anim];
}
// Caméra à l'instant t (0..1) : la même pour le rendu sur PC et pour les halos ajoutés à l'écran
inline Camera animCamera(int anim, float t) {
    const Camera& front = SPRITE_CAMS[SV_FRONT];
    if (anim != AN_LIGHTS) return animBlend(front, SPRITE_CAMS[animTarget(anim)], animEase(t));
    Camera low = {162, 11, 9.4f}, end = {206, 11, 9.4f};            // balayage devant les phares
    if (t < 0.25f) return animBlend(front, low, animEase(t / 0.25f));
    if (t < 0.80f) return animBlend(low, end, animEase((t - 0.25f) / 0.55f));
    return animBlend(end, front, animEase((t - 0.80f) / 0.20f));
}

// Dessine l'image n par-dessus buf (fond déjà en place) ; (ox, oy) : origine de la vue. Rend le rectangle touché.
Rect animDraw(int anim, int n, Color* buf, int stride, int ox, int oy, const Rect& clip);
