// Données partagées : véhicule, multimédia, réglages. Aucune dépendance Arduino.
#pragma once
#include <stdint.h>

enum Opening { DOOR_FL, DOOR_FR, DOOR_RL, DOOR_RR, HOOD_OPEN, TRUNK_OPEN, OPENING_COUNT };

enum Cruise : uint8_t { CR_OFF, CR_REG_READY, CR_REG_ON, CR_REG_PAUSE, CR_LIM_READY, CR_LIM_ON, CR_LIM_PAUSE };

#define CUSTOM_COUNT 6

struct Vehicle {
    bool canAlive = false;
    uint32_t lastFrameMs = 0;

    // moteur / roulage ; *Valid = trame déjà reçue
    uint16_t rpm = 0;
    float speed = 0;
    int coolant = 0;
    int throttle = 0;
    uint32_t odometer = 0;    // km au compteur, 0 = pas encore reçu
    bool beltValid = false, belt = false;   // ceinture conducteur bouclée
    bool lockValid = false, locked = false;   // centralisation : portes verrouillées
    uint32_t fuelSteps = 0;   // compteur de carburant cumulé (pas du calculateur moteur)
    bool fuelValid = false;
    uint32_t carClock = 0;    // horloge de la voiture, en secondes (sert à savoir combien de temps elle est restée coupée)
    bool carClockValid = false;
    uint8_t fuelLevel = 0;    // litres dans le réservoir, mesure brute (le carburant ballotte)
    bool fuelLevelValid = false;
    float steering = 0;       // degrés, + = droite
    bool rpmValid = false, speedValid = false, coolantValid = false, steeringValid = false;

    bool open[OPENING_COUNT] = {false, false, false, false, false, false};
    bool pos = false, low = false, high = false, fogF = false, fogR = false;
    bool turnL = false, turnR = false;
    bool handbrake = false, brake = false, reverse = false;
    bool neutral = false, engaged = false;
    uint8_t gear = 0;           // rapport estimé 1..6, 0 = inconnu

    Cruise cruise = CR_OFF;
    int cruiseTarget = 0;     // km/h, 0 = pas de consigne

    float custom[CUSTOM_COUNT] = {0, 0, 0, 0, 0, 0};
    bool customValid[CUSTOM_COUNT] = {false, false, false, false, false, false};

    bool anyOpen() const { for (bool o : open) if (o) return true; return false; }
    bool anyLight() const { return pos || low || high || fogF; }
};

struct Media {
    bool connected = false;   // iPhone relié en BLE
    bool playing = false;
    char title[96] = "";
    char artist[96] = "";
    char app[32] = "";
    char album[96] = "";
    float duration = 0, elapsed = 0;
    float phoneVolume = -1;   // volume de l'iPhone 0..1 (-1 : inconnu)

    // volume de l'autoradio (envoyé par l'appli à chaque changement)
    int volume = -1, volumeMax = 0;
    // température extérieure du lieu actuel (météo envoyée par l'autoradio)
    bool outValid = false;
    float outTemp = 0;
    uint32_t volumeSeq = 0;

    bool clockValid = false;
    int hour = 0, minute = 0, second = 0;
    int day = 0, month = 0, weekday = 0;   // 0 = inconnu ; weekday 0 = dimanche
};

enum Sensor : uint8_t {
    S_COOLANT, S_THROTTLE, S_STEERING, S_SPEED, S_RPM, S_CRUISE, S_CLOCK, S_MEDIA, S_GEAR, S_NONE,
    S_FUEL_LEVEL, S_FUEL_RATE, S_BUILTIN_END,     // valeurs figées : elles sont enregistrées dans les réglages
    S_CUSTOM0 = 16
};

enum DataType : uint8_t { DT_U8, DT_U16BE, DT_U16LE, DT_I8, DT_I16BE };

struct CustomChannel {
    bool enabled = false;
    char name[24] = "";
    char unit[10] = "";
    uint32_t id = 0;
    uint8_t offset = 0;
    uint8_t type = DT_U8;
    float factor = 1, add = 0, min = 0, max = 100;
};

enum Page : uint8_t { PAGE_HOME, PAGE_DRIVE, PAGE_CAR, PAGE_FUEL, PAGE_COUNT };
static const int TANK_LITRES = 68;

#define SETTINGS_VERSION 1
#define GEAR_COUNT 6
static const uint8_t GEAR_REF_SPEED[GEAR_COUNT] = {20, 40, 60, 80, 100, 120};

struct Settings {
    uint32_t version = SETTINGS_VERSION;
    uint16_t shiftRpm = 5000, warnOffset = 500, redlineRpm = 6500;
    uint8_t theme = 0;
    uint8_t brightDay = 100, brightNight = 40;
    // zone masquée par la casquette, en pixels
    uint8_t marginL = 55, marginR = 15, marginT = 55, marginB = 15;
    uint8_t startPage = PAGE_HOME;
    uint8_t slots[6] = {S_COOLANT, S_THROTTLE, S_FUEL_RATE, S_SPEED, S_CRUISE, S_FUEL_LEVEL};
    bool popupDoors = true, popupLights = true, popupReverse = true;
    CustomChannel custom[CUSTOM_COUNT];
    // Rapports : régime lu à la vitesse GEAR_REF_SPEED (0 = rapport absent).
    // Tout nouveau réglage s'ajoute à la fin, sinon les réglages enregistrés sont perdus.
    // Boîte JR5 à 5 vitesses, pont 4,07, pneus 205/55 R16 (8,5 / 15,3 / 21,6 / 29,3 / 34,7 km/h à 1000 tr/min)
    uint16_t gearRpm[GEAR_COUNT] = {2360, 2610, 2780, 2730, 2880, 0};
    // page Voiture : vue 3/4 arrière à partir de cette vitesse (0 = jamais)
    uint8_t rearViewKmh = 50;
    // moteur froid (0 = désactivé) : zone rouge abaissée tant que l'eau est sous coldTemp
    uint16_t coldRpm = 3500;
    uint8_t coldTemp = 60;
    uint16_t adviceRpm = 2800;   // conseil de rapport supérieur au-delà de ce régime (0 = désactivé)
    bool safetyAlerts = true;    // frein à main ou ouvrant en roulant
    bool tripSummary = true;     // résumé du trajet à l'arrêt
    uint16_t fuelUl = 80;        // carburant par pas du compteur moteur, en µL (étalonnage de la consommation)
    bool popupBelt = true;       // bandeau ceinture bouclée / débouclée
    bool popupLock = true;       // bandeau centralisation
    // ---- personnalisation depuis l'autoradio (ajoutés le 17/12/2026) ----
    uint8_t accentR = 255, accentG = 120, accentB = 0;   // couleur perso (theme == THEME_CUSTOM)
    uint8_t homeSlots[4] = {S_SPEED, S_RPM, S_COOLANT, S_CRUISE};   // indicateurs en bas de l'accueil
    uint8_t pageMask = (1 << PAGE_COUNT) - 1;   // pages parcourues par le bouton du volant
    uint8_t topLeft = 0;      // TL_AUTO : heure hors accueil, sinon température ou nom
    uint8_t topRight = 0;     // TR_ODOMETER
    char carName[16] = "LAGUNA II";
    bool shiftLights = true;  // rampe de passage de rapport en haut
    bool popupVolume = true;  // volume de l'autoradio en haut
    bool roadAnim = true;     // route et roues qui défilent en roulant
    uint8_t tankL = 68;       // contenance du réservoir
    uint8_t fuelAmber = 10, fuelRed = 6;   // litres : carburant orange, puis rouge
    uint8_t hotTemp = 112;    // témoin de température d'eau
    uint8_t lightsSec = 35;   // durée du bandeau des feux (dixièmes de seconde)
    uint8_t toastSec = 25;    // durée des bandeaux ceinture, verrouillage (dixièmes de seconde)
};

enum TopLeft : uint8_t { TL_AUTO, TL_CLOCK, TL_TEMP, TL_NAME, TL_NONE, TL_COUNT };
enum TopRight : uint8_t { TR_ODOMETER, TR_TRIP, TR_RANGE, TR_TEMP, TR_NONE, TR_COUNT };

#define THEME_COUNT 4
#define THEME_CUSTOM THEME_COUNT   // couleur choisie librement (accentR/G/B)
