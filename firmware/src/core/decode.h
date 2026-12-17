// Décodage des trames CAN de la Laguna II (écoute seule).
#pragma once
#include "model.h"

class Decoder {
public:
    // Retourne true si le bouton « répéter la voix » vient d'être pressé
    bool frame(Vehicle& v, const Settings& s, uint32_t id, uint8_t dlc, const uint8_t* d, uint32_t now);
    // Remet tout à zéro si le bus se tait
    void timeout(Vehicle& v, uint32_t now);

private:
    bool voiceDown = false;
    bool cruiseIsLimiter = false;
    // survivent à la remise à zéro du véhicule
    int fuelLast = -1;
    uint32_t fuelSteps = 0;
};

// Le rapport n'est pas sur le CAN : il est déduit du couple vitesse / régime
class GearEstimator {
public:
    uint8_t update(const Vehicle& v, const Settings& s, uint32_t now);

private:
    uint8_t shown = 0, candidate = 0;
    uint32_t since = 0;
};
