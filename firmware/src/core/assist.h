// Aides à la conduite : alertes, moteur froid, conseil de rapport, résumé de trajet. Aucune dépendance Arduino.
#pragma once
#include "model.h"

struct Trip {
    float km = 0, maxKmh = 0;
    uint32_t seconds = 0;                                  // moteur tournant depuis le premier mouvement
    float litres = 0;
    float consumption() const { return km >= 0.5f ? litres * 100 / km : 0; }
    float average() const { return seconds >= 10 ? km * 3600.0f / seconds : 0; }
};

// Ce qui survit à la coupure de l'alimentation
struct TripMemory {
    uint32_t magic = 0;
    Trip trip;
    float totalKm = 0, totalLitres = 0;    // depuis la dernière remise à zéro
    uint32_t carClock = 0;                 // horloge de la voiture à l'enregistrement
    static const uint32_t MAGIC = 0x54524931;
};

class Assist {
public:
    // mémoire : relue au démarrage, à enregistrer quand wantSave() le demande
    void restore(const TripMemory& m);
    TripMemory memory() const;
    bool wantSave(uint32_t now);
    void resetTotal();
    uint32_t resetCount = 0;          // augmente à chaque remise à zéro (affichage d'un bandeau)
    float totalKm = 0, totalLitres = 0;
    float totalConsumption() const { return totalKm >= 1 ? totalLitres * 100 / totalKm : 0; }

    void update(const Vehicle& v, const Settings& s, uint32_t now);

    // zone rouge et passage de rapport abaissés tant que le moteur est froid
    void apply(Settings& s) const;

    bool cold = false;
    bool handbrakeAlert = false, doorAlert = false, beltAlert = false;   // en roulant
    bool upshift = false;
    bool showTrip = false;                                  // à l'arrêt depuis un moment
    Trip trip;

    // carburant
    bool levelValid = false;
    int levelRaw = 0;
    float level = 0;                  // médiane de la dernière minute
    bool flowValid = false;
    float flowLh = 0, l100 = 0;       // débit, et consommation instantanée (0 sous 5 km/h)
    bool moving = false;
    static const int HISTORY = 60;    // une valeur toutes les 5 s : 5 minutes
    float history[HISTORY] = {};      // L/100 en roulant, -L/h à l'arrêt
    int historyCount = 0;
    uint32_t historyVersion = 0;
    float range() const;              // autonomie en km, 0 si inconnue

private:
    uint32_t last = 0, adviceSince = 0, stoppedSince = 0, offSince = 0;
    float msLeft = 0;
    bool expired = false;
    uint32_t fuelSeen = 0, unbuckledSince = 0;
    bool fuelStarted = false;
    uint8_t levels[60] = {};
    int levelCount = 0, levelPos = 0;
    uint32_t levelAt = 0;
    struct Sample { uint32_t ms, steps; float metres; };
    Sample samples[16] = {};
    int sampleCount = 0;
    uint32_t sampleAt = 0, historyAt = 0, histSteps = 0;
    float metres = 0, histMetres = 0;
    bool histStarted = false;
    uint32_t clock = 0, savedClock = 0, savedAt = 0;
    bool clockChecked = true;
    float savedKm = 0, savedLitres = 0;
    // geste de remise à zéro : régulateur puis limiteur, deux fois, à l'arrêt
    uint8_t cruiseSide = 0;           // 1 régulateur, 2 limiteur
    uint32_t swapAt[2] = {};
};
