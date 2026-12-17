#include "assist.h"
#include <string.h>

static const float ROLLING_KMH = 5;
static const uint32_t ADVICE_MS = 1200, TRIP_STOP_MS = 20000, TRIP_ENGINE_OFF_MS = 5000, NEW_TRIP_MS = 10 * 60 * 1000;

void Assist::update(const Vehicle& v, const Settings& s, uint32_t now) {
    uint32_t dt = last ? now - last : 0;
    last = now;
    if (dt > 2000) dt = 2000;
    bool speedOk = v.canAlive && v.speedValid, running = v.canAlive && v.rpmValid && v.rpm > 300;
    float speed = speedOk ? v.speed : 0;

    // moteur froid (2 °C d'hystérésis)
    if (!s.coldRpm || !v.canAlive || !v.coolantValid) cold = false;
    else if (v.coolant < s.coldTemp) cold = true;
    else if (v.coolant >= s.coldTemp + 2) cold = false;

    // après le plein : régulateur -> limiteur deux fois en moins de 8 s, à l'arrêt = conso remise à zéro
    if (v.canAlive) {
        uint8_t side = (v.cruise == CR_REG_READY || v.cruise == CR_REG_ON || v.cruise == CR_REG_PAUSE) ? 1
                     : (v.cruise == CR_LIM_READY || v.cruise == CR_LIM_ON || v.cruise == CR_LIM_PAUSE) ? 2 : 0;
        if (side == 2 && cruiseSide == 1) {
            swapAt[0] = swapAt[1];
            swapAt[1] = now ? now : 1;
            if (swapAt[0] && now - swapAt[0] <= 8000 && speed < ROLLING_KMH) {
                resetTotal();
                swapAt[0] = swapAt[1] = 0;
            }
        }
        if (side) cruiseSide = side;
    }

    handbrakeAlert = s.safetyAlerts && speed >= ROLLING_KMH && v.handbrake;
    doorAlert = s.safetyAlerts && speed >= ROLLING_KMH && v.anyOpen();
    // ceinture : laisse quelques secondes pour la boucler en partant
    bool unbuckled = s.safetyAlerts && v.canAlive && v.beltValid && !v.belt && speed >= 10;
    if (!unbuckled) unbuckledSince = 0;
    else if (!unbuckledSince) unbuckledSince = now ? now : 1;
    beltAlert = unbuckled && now - unbuckledSince >= 4000;

    // conseil : monter un rapport en conduite tranquille, si le suivant ne fait pas tomber le moteur trop bas
    bool want = false;
    if (s.adviceRpm && speed >= 15 && v.engaged && !v.brake && !v.reverse && v.gear >= 1 && v.gear < GEAR_COUNT &&
        s.gearRpm[v.gear] && v.throttle < 60) {
        int threshold = cold && s.coldRpm < s.adviceRpm ? s.coldRpm : s.adviceRpm;
        float nextRpm = speed * s.gearRpm[v.gear] / GEAR_REF_SPEED[v.gear];
        want = v.rpm >= threshold && nextRpm >= 1300;
    }
    if (!want) adviceSince = 0;
    else if (!adviceSince) adviceSince = now | 1;
    upshift = want && (int32_t)(now - adviceSince) >= (int32_t)ADVICE_MS;

    // après un redémarrage : la voiture est-elle restée coupée plus de 10 minutes ?
    if (v.canAlive && v.carClockValid) {
        clock = v.carClock;
        if (!clockChecked) {
            clockChecked = true;
            if (savedClock && clock - savedClock >= NEW_TRIP_MS / 1000) expired = true;
        }
    }

    // trajet : un nouveau commence au premier mouvement après 10 minutes moteur coupé
    if (!running && speed < 1) {
        if (!offSince) offSince = now ? now : 1;
        if (now - offSince >= NEW_TRIP_MS) expired = true;     // le résumé reste affiché jusqu'au départ suivant
    } else {
        offSince = 0;
        if (expired && speed >= 1) {
            trip = Trip();
            msLeft = 0;
            expired = false;
        }
    }
    if (v.fuelValid) {                     // carburant : seulement les pas vus pendant le trajet
        if (fuelStarted && v.fuelSteps >= fuelSeen && v.fuelSteps - fuelSeen < 2000 && trip.km > 0) {
            float l = (v.fuelSteps - fuelSeen) * s.fuelUl * 1e-6f;
            trip.litres += l;
            totalLitres += l;
        }
        fuelSeen = v.fuelSteps;
        fuelStarted = true;
    }
    if (speed > 300) speed = 0;   // valeur aberrante : ni distance ni vitesse max
    if (speed >= 1) {
        trip.km += speed * dt / 3600000.0f;
        totalKm += speed * dt / 3600000.0f;
        if (speed > trip.maxKmh) trip.maxKmh = speed;
    }
    if (trip.km > 0 && (running || speed >= 1)) {
        msLeft += dt;
        while (msLeft >= 1000) { trip.seconds++; msLeft -= 1000; }
    }

    metres += speed * dt / 3600.0f;

    // niveau : une mesure par seconde, médiane de la dernière minute
    levelValid = v.canAlive && v.fuelLevelValid;
    if (!levelValid) levelCount = 0;
    else {
        levelRaw = v.fuelLevel;
        if (!levelCount || now - levelAt >= 1000) {
            levels[levelPos] = v.fuelLevel;
            levelPos = (levelPos + 1) % 60;
            if (levelCount < 60) levelCount++;
            levelAt = now;
            uint8_t sorted[60];
            memcpy(sorted, levels, sizeof sorted);
            int n = levelCount;
            if (n < 60) {                           // le début du tableau seulement
                int start = (levelPos - n + 60) % 60;
                for (int i = 0; i < n; i++) sorted[i] = levels[(start + i) % 60];
            }
            for (int i = 1; i < n; i++)
                for (int j = i; j > 0 && sorted[j] < sorted[j - 1]; j--) { uint8_t t = sorted[j]; sorted[j] = sorted[j - 1]; sorted[j - 1] = t; }
            level = n % 2 ? sorted[n / 2] : (sorted[n / 2 - 1] + sorted[n / 2]) / 2.0f;
        }
    }

    // consommation instantanée : sur les 3 dernières secondes
    flowValid = false;
    if (v.canAlive && v.fuelValid) {
        if (!sampleCount || now - sampleAt >= 250) {
            if (sampleCount == 16) { memmove(samples, samples + 1, sizeof(Sample) * 15); sampleCount--; }
            samples[sampleCount++] = {now, v.fuelSteps, metres};
            sampleAt = now;
        }
        int first = 0;
        while (first < sampleCount - 2 && now - samples[first].ms > 3000) first++;
        const Sample &a0 = samples[first], &a1 = samples[sampleCount - 1];
        float secs = (a1.ms - a0.ms) / 1000.0f;
        if (secs >= 1) {
            float litres = (a1.steps - a0.steps) * s.fuelUl * 1e-6f;
            flowLh = litres / secs * 3600;
            moving = speed >= 5;
            l100 = moving && a1.metres - a0.metres > 1 ? litres / ((a1.metres - a0.metres) / 1000) * 100 : 0;
            flowValid = true;
        }
        // historique : une barre toutes les 5 s
        if (!histStarted) { histStarted = true; historyAt = now; histSteps = v.fuelSteps; histMetres = metres; }
        else if (now - historyAt >= 5000) {
            float litres = (v.fuelSteps - histSteps) * s.fuelUl * 1e-6f, km = (metres - histMetres) / 1000;
            float secs = (now - historyAt) / 1000.0f;
            float value = km > 0.02f ? litres / km * 100 : -(litres / secs * 3600);
            if (historyCount == HISTORY) { memmove(history, history + 1, sizeof(float) * (HISTORY - 1)); historyCount--; }
            history[historyCount++] = value;
            historyVersion++;
            historyAt = now; histSteps = v.fuelSteps; histMetres = metres;
        }
    } else {
        sampleCount = 0;
        histStarted = false;
    }

    if (speed >= 1) stoppedSince = 0;
    else if (!stoppedSince) stoppedSince = now ? now : 1;
    uint32_t wait = running ? TRIP_STOP_MS : TRIP_ENGINE_OFF_MS;
    showTrip = s.tripSummary && trip.km >= 0.3f && stoppedSince && now - stoppedSince >= wait;
}

void Assist::apply(Settings& s) const {
    if (!cold) return;
    if (s.coldRpm < s.shiftRpm) s.shiftRpm = s.coldRpm;
    if (s.coldRpm + 500 < s.redlineRpm) s.redlineRpm = s.coldRpm + 500;
}

float Assist::range() const {
    if (!levelValid) return 0;
    float c = trip.km >= 20 || totalKm < 20 ? (trip.km >= 3 ? trip.consumption() : 0) : totalConsumption();
    return c > 1 ? level / c * 100 : 0;
}

void Assist::restore(const TripMemory& m) {
    if (m.magic != TripMemory::MAGIC) return;
    trip = m.trip;
    totalKm = m.totalKm;
    totalLitres = m.totalLitres;
    savedClock = m.carClock;
    savedKm = trip.km;
    savedLitres = trip.litres;
    clockChecked = !savedClock;               // sans horloge : on continue le même trajet
}

TripMemory Assist::memory() const {
    TripMemory m;
    m.magic = TripMemory::MAGIC;
    m.trip = trip;
    m.totalKm = totalKm;
    m.totalLitres = totalLitres;
    m.carClock = clock ? clock : savedClock;
    return m;
}

// Écrire la mémoire flash le moins souvent possible : à l'arrêt après un déplacement,
// et toutes les 2 minutes en roulant (la coupure peut arriver à tout moment)
bool Assist::wantSave(uint32_t now) {
    // Chaque écriture en Flash prive l'écran d'image quelques millisecondes : on écrit peu.
    // Une fois à chaque arrêt après avoir roulé, sinon toutes les 10 minutes (ralenti, long trajet).
    bool forced = savedKm < 0 || trip.km < savedKm;
    bool drove = trip.km - savedKm > 0.05f;
    bool changed = drove || trip.litres - savedLitres > 0.02f;
    bool stopped = stoppedSince && now - stoppedSince >= 3000;
    bool due = now - savedAt >= 600000;
    if (!forced && !(stopped && drove) && !(changed && due)) return false;
    savedAt = now;
    savedKm = trip.km;
    savedLitres = trip.litres;
    return true;
}

void Assist::resetTotal() {
    totalKm = totalLitres = 0;
    resetCount++;
    savedKm = -1;                             // enregistrer la remise à zéro
}
