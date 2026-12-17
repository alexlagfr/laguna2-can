// Table des trames vues sur le bus, avec apprentissage « bruit / action ».
#pragma once
#include <stdint.h>
#include <string.h>

#define SNIFF_MAX 96

struct SniffEntry {
    uint32_t id;
    uint32_t count, lastSeen, interval;
    uint32_t changedAt[8];   // millis du dernier changement de chaque octet
    uint8_t dlc;
    uint8_t data[8];
    uint8_t base[8];         // état au début de l'action
    uint8_t noise[8];        // bits qui bougent tout seuls
    uint8_t act[8];          // bits modifiés pendant l'action
};

enum LearnPhase : uint8_t { LEARN_OFF, LEARN_NOISE, LEARN_ACTION };

struct Sniffer {
    SniffEntry e[SNIFF_MAX];
    int count = 0;
    LearnPhase phase = LEARN_OFF;

    // Retourne true si les données ont changé (ou nouvel identifiant)
    bool add(uint32_t id, uint8_t dlc, const uint8_t* d, uint32_t now) {
        if (dlc > 8) dlc = 8;
        SniffEntry* s = nullptr;
        for (int i = 0; i < count; i++)
            if (e[i].id == id) { s = &e[i]; break; }
        if (!s) {
            if (count >= SNIFF_MAX) return false;
            s = &e[count++];
            memset(s, 0, sizeof(*s));
            s->id = id;
            s->dlc = dlc;
            memcpy(s->data, d, dlc);
            memcpy(s->base, d, dlc);
            s->count = 1;
            s->lastSeen = now;
            return true;
        }
        bool changed = false;
        for (int i = 0; i < dlc; i++) {
            uint8_t diff = s->data[i] ^ d[i];
            if (diff) { s->changedAt[i] = now; changed = true; }
            if (phase == LEARN_NOISE) s->noise[i] |= diff;
            if (phase == LEARN_ACTION) s->act[i] |= s->base[i] ^ d[i];
            s->data[i] = d[i];
        }
        s->dlc = dlc;
        s->count++;
        s->interval = now - s->lastSeen;
        s->lastSeen = now;
        return changed;
    }

    void learn(LearnPhase p) {
        for (int i = 0; i < count; i++) {
            if (p == LEARN_NOISE) memset(e[i].noise, 0, 8);
            if (p == LEARN_ACTION) { memset(e[i].act, 0, 8); memcpy(e[i].base, e[i].data, 8); }
        }
        phase = p;
    }

    void clear() { count = 0; phase = LEARN_OFF; }
};
