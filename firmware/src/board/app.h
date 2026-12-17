// État partagé entre les tâches (CAN, web, affichage).
#pragma once
#include <string>
#include <Arduino.h>
#include "../core/assist.h"
#include "../core/decode.h"
#include "../core/model.h"
#include "../core/sniffer.h"

struct SimState {
    bool active = false;
    uint32_t until = 0;
    Vehicle v;
};

struct RecEntry { uint32_t ms; uint16_t id; uint8_t dlc; uint8_t data[8]; };

struct App {
    SemaphoreHandle_t lock = nullptr;
    Vehicle vehicle;            // réel, alimenté par le CAN
    SimState sim;               // simulation depuis le web
    Settings settings;
    Decoder decoder;
    Sniffer* sniffer = nullptr;

    uint32_t totalFrames = 0;
    uint16_t fps = 0;
    volatile bool buttonPressed = false;
    volatile int pageRequest = -1;
    volatile bool totalReset = false;
    float totalKm = 0, totalLitres = 0;   // copie pour l'API (autoradio)
    struct Fuel {
        bool levelValid = false, flowValid = false, moving = false;
        float level = 0, flowLh = 0, l100 = 0, range = 0;
        float tripKm = 0, tripLitres = 0, tripMaxKmh = 0;
        uint32_t tripSeconds = 0;
    } fuel;
    volatile int volume = -1, volumeMax = 0;
    volatile float outTemp = 0;
    volatile uint32_t outAt = 0;          // millis() de la dernière météo reçue (0 : jamais)
    volatile uint32_t volumeSeq = 0;
    volatile bool settingsDirty = false;
    volatile uint8_t currentPage = 0;
    volatile uint8_t gear = 0;

    // boîte noire : changements de trames
    RecEntry* rec = nullptr;
    uint32_t recCap = 0, recCount = 0, recStart = 0;
    volatile bool recording = false;
    volatile bool serialDump = false;

    // À appeler verrou pris
    Vehicle shown(uint32_t now) {
        if (sim.active && (int32_t)(now - sim.until) < 0) return sim.v;
        sim.active = false;
        return vehicle;
    }
};

extern App app;

struct Locked {
    Locked() { xSemaphoreTake(app.lock, portMAX_DELAY); }
    ~Locked() { xSemaphoreGive(app.lock); }
};

namespace store {
void load(Settings& s);
void save(const Settings& s);
void loadTrip(TripMemory& m);
void saveTrip(const TripMemory& m);
extern uint32_t lastTripSave, tripSaves;
}
namespace canbus {
void begin(uint16_t kbps);
void restart(uint16_t kbps);
const char* state();
uint32_t errors();
}
namespace ble {
void begin();
void read(Media& m);
void setClock(int hour, int minute, int second, int day, int month, int year);
bool command(uint8_t cmd);
bool busy();   // connexion ou découverte des services de l'iPhone en cours (bus mémoire chargé)
}
namespace web {
void begin();
#ifndef EMULATEUR
// requête sur l'API sans réseau ("GET", "/api/page?p=1", corps JSON ou "") ; renvoie le code HTTP
int request(const char* method, const char* target, const char* body, std::string& out);
#endif
}
