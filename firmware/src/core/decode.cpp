#include "decode.h"
#include <math.h>

static float decodeCustom(const CustomChannel& c, uint8_t dlc, const uint8_t* d, bool& ok) {
    int need = (c.type == DT_U8 || c.type == DT_I8) ? 1 : 2;
    ok = c.offset + need <= dlc;
    if (!ok) return 0;
    const uint8_t* p = d + c.offset;
    float raw;
    switch (c.type) {
        case DT_U16BE: raw = (uint16_t)((p[0] << 8) | p[1]); break;
        case DT_U16LE: raw = (uint16_t)((p[1] << 8) | p[0]); break;
        case DT_I8:    raw = (int8_t)p[0]; break;
        case DT_I16BE: raw = (int16_t)((p[0] << 8) | p[1]); break;
        default:       raw = p[0]; break;
    }
    return raw * c.factor + c.add;
}

bool Decoder::frame(Vehicle& v, const Settings& s, uint32_t id, uint8_t dlc, const uint8_t* d, uint32_t now) {
    v.canAlive = true;
    v.lastFrameMs = now;
    for (int i = 0; i < CUSTOM_COUNT; i++) {
        const CustomChannel& c = s.custom[i];
        if (!c.enabled || c.id != id) continue;
        bool ok;
        float val = decodeCustom(c, dlc, d, ok);
        if (ok) { v.custom[i] = val; v.customValid[i] = true; }
    }

    switch (id) {
        case 0x0FA:   // injection : régime, papillon, contacteur de frein
            if (dlc >= 2) { v.rpm = ((d[0] << 8) | d[1]) / 8; v.rpmValid = true; }
            if (dlc >= 4) v.throttle = d[3] * 100 / 255;
            if (dlc >= 5) v.brake = d[4] & 0x40;
            break;

        case 0x77A: { // température d'eau, régulateur / limiteur
            if (dlc >= 1 && d[0] >= 40 && d[0] <= 180) { v.coolant = d[0] - 40; v.coolantValid = true; }
            if (dlc >= 2) {                       // compteur de carburant qui tourne en boucle sur 256
                if (fuelLast >= 0) fuelSteps += (uint8_t)(d[1] - fuelLast);
                fuelLast = d[1];
                v.fuelSteps = fuelSteps;
                v.fuelValid = true;
            }
            if (dlc < 5) break;
            uint8_t st = d[4];
            int target = dlc >= 8 ? d[7] : 0xFE;
            bool has = target >= 30 && target <= 240;
            if (st == 0x12)                 { v.cruise = CR_REG_ON; cruiseIsLimiter = false; }
            else if (st == 0x06)            { v.cruise = CR_LIM_ON; cruiseIsLimiter = true; }
            else if (st == 0x02 && has)     { v.cruise = cruiseIsLimiter ? CR_LIM_PAUSE : CR_REG_PAUSE; }
            else if (st & 0x10)             { v.cruise = CR_REG_READY; cruiseIsLimiter = false; }
            else if (st & 0x08)             { v.cruise = CR_LIM_READY; cruiseIsLimiter = true; }
            else                            v.cruise = CR_OFF;
            v.cruiseTarget = (v.cruise != CR_OFF && has) ? target : 0;
            break;
        }

        case 0x741:   // vitesse consolidée, 0,01 km/h
            if (dlc >= 2) {
                uint16_t raw = (d[0] << 8) | d[1];
                // 0xFFFF (et voisins) = vitesse indisponible, envoyée à la mise du contact : pas 655 km/h
                if (raw < 0xFF00) { v.speed = raw / 100.0f; v.speedValid = true; }
                else v.speedValid = false;
            }
            break;

        case 0x201:   // angle volant, signe + amplitude
            if (dlc >= 6) {
                uint16_t raw = (d[4] << 8) | d[5];
                v.steeringValid = raw != 0x0000 && raw != 0xFFFF;
                if (v.steeringValid) {
                    float deg = (raw & 0x7FFF) * 0.1f;
                    v.steering = (raw & 0x8000) ? deg : -deg;
                }
            }
            break;

        case 0x766:   // UCH : ouvrants, éclairage, boîte, clignotants
            if (dlc >= 8) {
                v.open[DOOR_FL] = d[0] & 0x08;
                v.open[DOOR_FR] = d[0] & 0x10;
                v.open[DOOR_RL] = d[0] & 0x20;
                v.open[DOOR_RR] = d[0] & 0x40;
                v.open[TRUNK_OPEN] = d[0] & 0x80;
                v.pos = d[0] & 0x04;
                v.low = d[5] & 0x80;
                v.high = d[5] & 0x40;
                v.neutral = (d[5] & 0x0F) == 0x04;
                v.engaged = (d[5] & 0x0F) == 0x05;
                v.turnL = d[7] & 0x10;
                v.turnR = d[7] & 0x20;
                v.locked = d[2] & 0x10;               // centralisation : 1 verrouillé, 0 déverrouillé
                v.lockValid = true;
            }
            break;

        case 0x731:   // ceinture conducteur : bit 0 de l'octet 4 à 1 quand elle est débouclée
            if (dlc >= 5) {
                v.belt = !(d[4] & 0x01);
                v.beltValid = true;
            }
            break;

        case 0x5EC:
            if (dlc >= 5) v.fogF = d[4] & 0x02;
            if (dlc >= 4) {
                v.carClock = (uint32_t)d[0] << 24 | (uint32_t)d[1] << 16 | d[2] << 8 | d[3];
                v.carClockValid = true;
            }
            break;

        case 0x386:
            if (dlc >= 6) v.reverse = d[5] & 0x02;
            break;

        case 0x711:   // combiné : frein à main, antibrouillard arrière
            if (dlc >= 1) v.handbrake = (d[0] & 0x04) || (dlc >= 2 && (d[1] & 0x04));
            if (dlc >= 6) v.fogR = d[5] & 0x08;
            if (dlc >= 8) {                       // carburant en litres (vérifié avec le mode diag du compteur)
                v.fuelLevel = d[7] & 0x7F;
                v.fuelLevelValid = true;
            }
            if (dlc >= 4) {                       // kilométrage total sur 3 octets
                uint32_t km = (uint32_t)d[1] << 16 | d[2] << 8 | d[3];
                if (km && km != 0xFFFFFF) v.odometer = km;
            }
            break;

        case 0x7B1:
            if (dlc >= 2) {
                bool down = d[1] == 0x80;
                bool pressed = down && !voiceDown;
                voiceDown = down;
                return pressed;
            }
            break;
    }
    return false;
}

void Decoder::timeout(Vehicle& v, uint32_t now) {
    if (v.canAlive && now - v.lastFrameMs > 2500) {
        v = Vehicle();
        voiceDown = false;
        v.fuelSteps = fuelSteps;
        fuelLast = -1;
    }
}

// Des plages qui se touchent : chaque rapport va jusqu'à mi-chemin (moyenne géométrique) de ses voisins,
// il n'y a donc pas de trou entre la 1re et le dernier rapport. keep = rapport affiché, élargi pour ne pas clignoter.
static uint8_t gearInRange(const Vehicle& v, const Settings& s, uint8_t keep) {
    float actual = v.speed * 1000.0f / v.rpm;          // km/h pour 1000 tr/min
    float ratio[GEAR_COUNT];
    for (int i = 0; i < GEAR_COUNT; i++) ratio[i] = s.gearRpm[i] ? GEAR_REF_SPEED[i] * 1000.0f / s.gearRpm[i] : 0;
    uint8_t found = 0;
    for (int i = 0; i < GEAR_COUNT; i++) {
        if (!ratio[i]) continue;
        float below = 0, above = 0;                     // rapports voisins définis
        for (int j = 0; j < GEAR_COUNT; j++) {
            if (ratio[j] && ratio[j] < ratio[i] && ratio[j] > below) below = ratio[j];
            if (ratio[j] > ratio[i] && (!above || ratio[j] < above)) above = ratio[j];
        }
        // aux deux extrémités : 25 % de marge, au-delà on est embrayé ou en roue libre
        float lo = below ? sqrtf(below * ratio[i]) : ratio[i] * 0.75f;
        float hi = above ? sqrtf(above * ratio[i]) : ratio[i] * 1.25f;
        if (keep == i + 1 && actual >= lo * 0.96f && actual <= hi * 1.04f) return keep;
        if (actual >= lo && actual < hi) found = i + 1;
    }
    return found;
}

uint8_t GearEstimator::update(const Vehicle& v, const Settings& s, uint32_t now) {
    if (!v.canAlive || v.neutral || v.reverse || v.speed < 4 || v.rpm < 700) {
        shown = candidate = 0;
        return 0;
    }
    uint8_t g = gearInRange(v, s, shown);
    if (g != candidate) {
        candidate = g;
        since = now;
    }
    // un rapport doit tenir un instant avant d'être affiché, pour ignorer les transitions
    if (now - since >= 300) shown = candidate;
    return shown;
}
