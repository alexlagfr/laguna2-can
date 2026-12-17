// Vues de la voiture pré-calculées sur PC (tools/make_sprites.sh) : l'écran n'a plus qu'à les recopier.
#pragma once
#include "car3d.h"
#include <string.h>

enum SpriteView { SV_FRONT, SV_REAR, SV_REVERSE, SV_DOOR_FL, SV_DOOR_FR, SV_DOOR_RL, SV_DOOR_RR, SV_TRUNK, SV_COUNT };

// Calques de lumière : différence avec la voiture éteinte. _LIT = variante quand les feux sont déjà allumés.
enum SpriteLayer { SL_POS, SL_LOW, SL_HIGH, SL_BRAKE, SL_BRAKE_LIT, SL_TURNL, SL_TURNL_LIT, SL_TURNR, SL_TURNR_LIT,
                   SL_REV, SL_FOGF, SL_FOGR, SL_COUNT };

// Cadre de référence des vues ; l'origine (SPRITE_OX, SPRITE_OY) y est le point visé
static const int SPRITE_VW = 650, SPRITE_VH = 410, SPRITE_OX = 325, SPRITE_OY = 213;

static const Camera SPRITE_CAMS[SV_COUNT] = {
    {215, 18, 10.6f}, {325, 18, 10.6f}, {0, 33, 13.0f},
    {248, 30, 10.6f}, {112, 30, 10.6f}, {292, 30, 10.6f}, {68, 30, 10.6f}, {332, 30, 10.6f}};

struct SpriteImage { int16_t x, y; uint16_t w, h; const uint16_t* data; uint32_t words; };   // x, y depuis l'origine

const SpriteImage& spriteBody(int view);
const SpriteImage& spriteLayer(int view, int layer);

// Les calques à superposer pour cet état des feux ; renvoie leur nombre
int spriteLayers(const CarPose& p, int* out);
// buf : image de largeur stride ; (ox, oy) : position de l'origine dans buf. mask (même taille que clip) : 1 sur la voiture.
void spriteDrawBody(int view, Color* buf, int stride, int ox, int oy, const Rect& clip, uint8_t* mask);
void spriteDrawLayer(int view, int layer, Color* buf, int stride, int ox, int oy, const Rect& clip);
