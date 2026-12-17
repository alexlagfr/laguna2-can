// Tests du décodage CAN sur PC, y compris rejeu des enregistrements faits dans la voiture.
#include "../src/core/assist.h"
#include "../src/core/decode.h"
#include "../src/core/sniffer.h"
#include <stdio.h>
#include <string.h>
#include <stdlib.h>
#include <set>

static int fails = 0, checks = 0;
#define CHECK(x) do { checks++; if (!(x)) { fails++; printf("ECHEC ligne %d : %s\n", __LINE__, #x); } } while (0)

static Vehicle v; static Settings s; static Decoder dec;
static bool send(uint32_t id, const char* hex, uint32_t now = 100) {
    uint8_t d[8]; int n = 0; unsigned b; int used;
    while (n < 8 && sscanf(hex, "%x%n", &b, &used) == 1) { d[n++] = b; hex += used; }
    return dec.frame(v, s, id, n, d, now);
}

int main() {
    send(0x0FA, "17 63 32 10 60 00 00 00");
    CHECK(v.rpm == 748); CHECK(v.throttle == 6); CHECK(v.brake);
    send(0x77A, "71 00 5E 81 12 00 00 7A");
    CHECK(v.coolant == 73); CHECK(v.cruise == CR_REG_ON); CHECK(v.cruiseTarget == 122);
    send(0x77A, "71 00 5E 81 02 00 00 7A"); CHECK(v.cruise == CR_REG_PAUSE);
    send(0x77A, "71 00 5E 81 14 00 00 FE"); CHECK(v.cruise == CR_REG_READY); CHECK(v.cruiseTarget == 0);
    send(0x77A, "71 00 5E 81 08 00 00 FE"); CHECK(v.cruise == CR_LIM_READY);
    send(0x77A, "71 00 5E 81 06 00 00 28"); CHECK(v.cruise == CR_LIM_ON); CHECK(v.cruiseTarget == 40);
    send(0x77A, "71 00 5E 81 02 00 00 28"); CHECK(v.cruise == CR_LIM_PAUSE);
    send(0x77A, "71 00 5E 81 00 00 00 FE"); CHECK(v.cruise == CR_OFF);
    send(0x741, "00 32"); CHECK((int)v.speed == 0);        // ancien défaut sous 1 km/h
    send(0x741, "23 F0"); CHECK((int)v.speed == 92);
    send(0x201, "00 00 00 00 81 F4"); CHECK(v.steering > 49.9f && v.steering < 50.1f);
    send(0x201, "00 00 00 00 01 F4"); CHECK(v.steering < -49.9f);
    send(0x766, "08 06 00 3E 00 84 00 00");
    CHECK(v.open[DOOR_FL]); CHECK(!v.open[DOOR_FR]); CHECK(v.low); CHECK(!v.high); CHECK(v.neutral);
    send(0x766, "F4 06 00 3F 00 C5 00 30");
    CHECK(v.open[DOOR_FR] && v.open[DOOR_RL] && v.open[DOOR_RR] && v.open[TRUNK_OPEN] && !v.open[DOOR_FL]);
    CHECK(v.pos && v.high && v.engaged && v.turnL && v.turnR);
    send(0x5EC, "00 00 00 00 02"); CHECK(v.fogF);
    send(0x386, "00 00 00 00 00 02"); CHECK(v.reverse);
    send(0x711, "04 00 00 00 00 98"); CHECK(v.handbrake); CHECK(v.fogR);
    send(0x711, "00 00 00 00 00 90"); CHECK(!v.handbrake); CHECK(!v.fogR);
    CHECK(!send(0x7B1, "00 2A")); CHECK(send(0x7B1, "00 80")); CHECK(!send(0x7B1, "00 80")); CHECK(!send(0x7B1, "00 2A"));
    s.custom[0] = CustomChannel(); s.custom[0].enabled = true; s.custom[0].id = 0x123;
    s.custom[0].type = DT_U16BE; s.custom[0].offset = 1; s.custom[0].factor = 0.5f; s.custom[0].add = -10;
    send(0x123, "00 01 00"); CHECK(v.customValid[0] && v.custom[0] == 118);
    send(0x0FA, "17", 100); send(0x766, "08", 100);       // trames trop courtes : ignorées
    CHECK(v.rpm == 748);
    dec.timeout(v, 5000); CHECK(!v.canAlive && v.rpm == 0 && !v.anyOpen());

    Sniffer* sn = new Sniffer();
    uint8_t a[2] = {0, 0}, b[2] = {1, 0}, c[2] = {1, 4};
    sn->add(1, 2, a, 0); sn->learn(LEARN_NOISE); sn->add(1, 2, b, 10); sn->add(1, 2, a, 20);
    sn->learn(LEARN_ACTION); sn->add(1, 2, c, 30); sn->learn(LEARN_OFF);
    CHECK((sn->e[0].act[0] & ~sn->e[0].noise[0]) == 0); CHECK((sn->e[0].act[1] & ~sn->e[0].noise[1]) == 4);

    // rapports
    {
        Settings gs; GearEstimator ge; Vehicle g;
        g.canAlive = true; g.engaged = true;
        auto run = [&](float speed, int rpm) { static uint32_t now = 0; g.speed = speed; g.rpm = rpm; ge.update(g, gs, now); now += 500; return (int)ge.update(g, gs, now); };
        for (int i = 0; i < GEAR_COUNT; i++) if (gs.gearRpm[i]) CHECK(run(GEAR_REF_SPEED[i], gs.gearRpm[i]) == i + 1);
        CHECK(run(30, 3540) == 1);              // proportionnel
        CHECK(run(60, 1000) == 0);              // embrayé, ralenti : aucun rapport ne colle
        g.neutral = true; CHECK(run(60, 3000) == 0); g.neutral = false;
        g.reverse = true; CHECK(run(20, 2500) == 0); g.reverse = false;
        CHECK(run(130, 3750) == 5);   // autoroute
        // aucun trou : de la 1re à la 5e, toute allure donne un rapport
        for (float k = 7.0f; k <= 43.0f; k += 0.25f) CHECK(run(k * 2.5f, 2500) >= 1);
        CHECK(run(150, 2500) == 0);             // bien au-delà de la 5e : débrayé
        gs.gearRpm[4] = 0; CHECK(run(100, 2880) == 4);   // 5e désactivée : la 4e reste la plus haute
    }

    // kilométrage
    {
        Decoder dec; Vehicle k; Settings ks;
        const uint8_t odo[8] = {0x00, 0x03, 0x6F, 0x9E, 0xC6, 0x90, 0x00, 0x0B};
        dec.frame(k, ks, 0x711, 8, odo, 100); CHECK(k.odometer == 225182);
        const uint8_t on[7] = {0, 0x94, 0xFF, 0xFE, 0x0C, 0, 0}, off[7] = {0, 0x94, 0xFF, 0xFE, 0x0D, 0, 0};
        dec.frame(k, ks, 0x731, 7, off, 110); CHECK(k.beltValid && !k.belt);
        dec.frame(k, ks, 0x731, 7, on, 120); CHECK(k.belt);
        uint8_t u[8] = {0x04, 0x16, 0x10, 0xFF, 0, 0xA4, 1, 1};
        dec.frame(k, ks, 0x766, 8, u, 130); CHECK(k.lockValid && k.locked);
        u[2] = 0; dec.frame(k, ks, 0x766, 8, u, 140); CHECK(!k.locked);
        uint8_t f[8] = {0x7A, 250, 0x5E, 0x81, 0x02, 0, 2, 0x5E};
        dec.frame(k, ks, 0x77A, 8, f, 160); f[1] = 4; dec.frame(k, ks, 0x77A, 8, f, 170); CHECK(k.fuelSteps == 10);
        const uint8_t lvl[8] = {0x04, 0x03, 0x6F, 0xA0, 0xC6, 0x93, 0xFF, 0x8E};
        dec.frame(k, ks, 0x711, 8, lvl, 180); CHECK(k.fuelLevelValid && k.fuelLevel == 14);
    }
    // carburant : médiane du niveau, consommation instantanée
    {
        Settings fs; Assist a; Vehicle c;
        c.canAlive = c.speedValid = c.rpmValid = c.fuelValid = c.fuelLevelValid = true; c.rpm = 2000; c.speed = 90;
        uint32_t t = 1000; float steps = 0;
        for (int k = 0; k < 600; k++) {          // 60 s à 90 km/h et 7,2 L/h = 8 L/100 ; niveau 13/14 ballotté
            t += 100; steps += 7.2f / 3600 / 80e-6f * 0.1f; c.fuelSteps = (uint32_t)steps;
            c.fuelLevel = (k % 3) ? 14 : (k % 2 ? 9 : 13);
            a.update(c, fs, t);
        }
        CHECK(a.levelValid && (int)a.level == 14);
        CHECK(a.moving && a.l100 > 7.5f && a.l100 < 8.5f); CHECK(a.flowLh > 6.8f && a.flowLh < 7.6f);
        CHECK(a.historyCount >= 10 && a.history[a.historyCount - 1] > 7.5f && a.history[a.historyCount - 1] < 8.5f);
        c.speed = 0;
        for (int k = 0; k < 50; k++) { t += 100; steps += 1.0f / 3600 / 80e-6f * 0.1f; c.fuelSteps = (uint32_t)steps; a.update(c, fs, t); }
        CHECK(!a.moving && a.flowLh > 0.8f && a.flowLh < 1.2f);
        // mémoire : enregistrée à l'arrêt, relue au démarrage ; nouveau trajet si coupée plus de 10 min
        c.carClockValid = true; c.carClock = 5000;
        for (int k = 0; k < 40; k++) { t += 100; a.update(c, fs, t); }
        CHECK(a.wantSave(t)); CHECK(!a.wantSave(t + 100));
        {   // ralenti à l'arrêt : pas d'écriture en Flash avant 10 minutes (elle fait sauter l'image)
            Assist i = a; uint32_t ti = t; float si = steps; int writes = 0;
            for (int k = 0; k < 9 * 600; k++) {
                ti += 100; si += 1.1f / 3600 / 80e-6f * 0.1f; c.fuelSteps = (uint32_t)si; i.update(c, fs, ti);
                if (i.wantSave(ti)) writes++;
            }
            CHECK(writes == 0);
            for (int k = 0; k < 2 * 600; k++) {
                ti += 100; si += 1.1f / 3600 / 80e-6f * 0.1f; c.fuelSteps = (uint32_t)si; i.update(c, fs, ti);
                if (i.wantSave(ti)) writes++;
            }
            CHECK(writes == 1);
        }
        TripMemory mem = a.memory(); CHECK(mem.carClock == 5000 && mem.trip.km > 1.4f && mem.totalLitres > 0.1f);
        Assist b; b.restore(mem); CHECK(b.trip.km == mem.trip.km && b.totalKm == mem.totalKm);
        c.carClock = 5000 + 300; c.speed = 30; uint32_t t2 = 500;
        for (int k = 0; k < 20; k++) { t2 += 100; b.update(c, fs, t2); }
        CHECK(b.trip.km > mem.trip.km);                          // 5 minutes coupée : même trajet
        Assist d; d.restore(mem); c.carClock = 5000 + 900; c.speed = 0;
        for (int k = 0; k < 20; k++) { t2 += 100; d.update(c, fs, t2); }
        c.speed = 30; for (int k = 0; k < 20; k++) { t2 += 100; d.update(c, fs, t2); }
        CHECK(d.trip.km < 0.1f && d.totalKm > mem.totalKm);      // 15 minutes : nouveau trajet, cumul gardé
        d.resetTotal(); CHECK(d.totalKm == 0 && d.wantSave(t2));
    }
    // remise à zéro de la conso : régulateur -> limiteur deux fois, à l'arrêt
    {
        Settings gs; Vehicle c; c.canAlive = c.speedValid = true; c.speed = 0;
        auto run = [&](Assist& a, std::initializer_list<Cruise> seq, uint32_t& t, uint32_t step) {
            for (Cruise x : seq) { c.cruise = x; t += step; a.update(c, gs, t); }
        };
        Assist a; a.totalKm = 50; a.totalLitres = 4; uint32_t t = 1000;
        run(a, {CR_OFF, CR_REG_READY, CR_OFF, CR_LIM_READY}, t, 500);
        CHECK(a.totalKm == 50 && a.resetCount == 0);                  // une fois : rien
        run(a, {CR_OFF, CR_REG_READY, CR_OFF, CR_LIM_READY}, t, 500);
        CHECK(a.totalKm == 0 && a.resetCount == 1);                   // deux fois : remis à zéro
        Assist b; b.totalKm = 50; t = 1000; c.speed = 60;
        run(b, {CR_REG_READY, CR_LIM_READY, CR_REG_READY, CR_LIM_READY}, t, 500);
        CHECK(b.resetCount == 0 && b.totalKm >= 50);               // en roulant : rien
        Assist d; d.totalKm = 50; t = 1000; c.speed = 0;
        run(d, {CR_REG_READY, CR_LIM_READY, CR_REG_READY}, t, 500); run(d, {CR_LIM_READY}, t, 9000);
        CHECK(d.totalKm == 50);                                       // trop lent : rien
    }
    // aides à la conduite
    {
        Settings as; Assist a; Vehicle c;
        c.canAlive = c.speedValid = c.rpmValid = c.coolantValid = true; c.coolant = 20; c.rpm = 900;
        uint32_t t = 1000;
        auto run = [&](int ms) { for (int k = 0; k < ms; k += 100) a.update(c, as, t += 100); };
        run(500); CHECK(a.cold && !a.handbrakeAlert && !a.upshift && !a.showTrip);
        Settings eff = as; a.apply(eff); CHECK(eff.shiftRpm == 3500 && eff.redlineRpm == 4000);
        c.coolant = 61; run(100); CHECK(a.cold);            // hystérésis
        c.coolant = 63; run(100); CHECK(!a.cold);
        eff = as; a.apply(eff); CHECK(eff.redlineRpm == as.redlineRpm);
        c.handbrake = true; run(100); CHECK(!a.handbrakeAlert);          // à l'arrêt : normal
        c.speed = 20; run(100); CHECK(a.handbrakeAlert);
        c.handbrake = false; c.open[TRUNK_OPEN] = true; run(100); CHECK(a.doorAlert && !a.handbrakeAlert);
        c.open[TRUNK_OPEN] = false;
        c.engaged = true; c.gear = 2; c.speed = 45; c.rpm = 3000; c.throttle = 30;
        run(500); CHECK(!a.upshift);                        // doit durer
        run(1500); CHECK(a.upshift);
        c.throttle = 90; run(100); CHECK(!a.upshift);       // accélération franche : pas de conseil
        c.throttle = 30; c.speed = 100; c.rpm = 2900; c.gear = 5; run(2000); CHECK(!a.upshift);  // pas de 6e
        // 1 minute à 60 km/h = 1 km de plus
        a = Assist(); t = 1000; c.speed = 60; c.rpm = 2000; c.gear = 3; run(60000);
        CHECK(a.trip.km > 0.98f && a.trip.km < 1.01f); CHECK(a.trip.seconds >= 59 && a.trip.seconds <= 60);
        CHECK((int)a.trip.maxKmh == 60); CHECK(a.trip.average() > 58 && a.trip.average() < 62);
        c.speed = 0; c.rpm = 800; run(10000); CHECK(!a.showTrip);        // feu rouge court
        run(15000); CHECK(a.showTrip);
        c.rpm = 0; run(9 * 60000); c.rpm = 800; c.speed = 30; run(1000); CHECK(a.trip.km > 0.9f);   // pause : même trajet
        c.speed = 0; c.rpm = 0; run(11 * 60000); CHECK(a.showTrip);      // résumé encore visible
        c.rpm = 800; c.speed = 30; run(1000); CHECK(a.trip.km < 0.05f);  // nouveau trajet
    }

    // rejeu des journaux
    const char* logs[2] = {"test/doors_scan.log", "test/cruise_test_drive.log"};
    for (const char* path : logs) {
        FILE* f = fopen(path, "r"); CHECK(f != nullptr); if (!f) continue;
        char line[256]; int frames = 0; Vehicle w; Decoder d2; std::set<int> states, targets; int maxCool = -99, doors = 0;
        while (fgets(line, sizeof line, f)) {
            char* id = strstr(line, "[0x"); char* data = strstr(line, "DATA:"); int skip = 5;
            if (!data) { data = strstr(line, "RAW:"); skip = 4; }
            if (!id || !data) continue;
            uint8_t dd[8]; int n = 0, used; unsigned x; const char* p = data + skip;
            while (n < 8 && sscanf(p, "%x%n", &x, &used) == 1 && used <= 3) { dd[n++] = x; p += used; }
            d2.frame(w, s, strtoul(id + 1, nullptr, 16), n, dd, frames++);
            states.insert(w.cruise); targets.insert(w.cruiseTarget);
            if (w.coolantValid && w.coolant > maxCool) maxCool = w.coolant;
            for (int i = 0; i < OPENING_COUNT; i++) if (w.open[i]) doors |= 1 << i;
        }
        fclose(f);
        printf("%s : %d trames, états régulateur {", path, frames);
        for (int st : states) printf("%d ", st);
        int tmin = 999, tmax = 0; for (int t : targets) if (t) { if (t < tmin) tmin = t; if (t > tmax) tmax = t; }
        printf("}, consignes %d..%d, eau max %d, masque ouvrants 0x%02X\n", tmin, tmax, maxCool, doors);
        CHECK(frames > 0);
    }
    printf("%d vérifications, %d échec(s)\n", checks, fails);
    return fails != 0;
}
