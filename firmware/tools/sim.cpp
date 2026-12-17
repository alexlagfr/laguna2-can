// Rend les écrans de l'interface sur PC : sim <dossier_sortie>
#include "../src/core/ui.h"
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <string>

static void save(const std::string& path, const Color* fb) {
    FILE* f = fopen(path.c_str(), "wb");
    fprintf(f, "P6 %d %d 255\n", SCREEN_W, SCREEN_H);
    for (int i = 0; i < SCREEN_W * SCREEN_H; i++) {
        Color v = fb[i];
        unsigned char o[3] = {(unsigned char)((v >> 11) * 255 / 31), (unsigned char)(((v >> 5) & 63) * 255 / 63), (unsigned char)((v & 31) * 255 / 31)};
        fwrite(o, 1, 3, f);
    }
    fclose(f);
}

int main(int argc, char** argv) {
    std::string dir = argc > 1 ? argv[1] : ".";
    static Color fb[2][SCREEN_W * SCREEN_H], bg[SCREEN_W * SCREEN_H];
    CarRenderer r;
    size_t px = 5120;
    r.init(malloc(px * 4), nullptr, px, malloc(CarRenderer::workSize()));

    Media m;
    m.connected = true; m.playing = true; m.clockValid = true; m.hour = 18; m.minute = 42; m.day = 10; m.month = 12; m.weekday = 4;
    strcpy(m.title, "La nuit je mens (Édition remasterisée)"); strcpy(m.artist, "Alain Bashung"); strcpy(m.app, "Musique");
    m.duration = 268; m.elapsed = 97;

    Vehicle v;
    v.canAlive = true; v.rpm = 3240; v.rpmValid = true; v.speed = 92; v.speedValid = true; v.coolant = 87; v.coolantValid = true;
    v.throttle = 34; v.steering = -48; v.steeringValid = true; v.engaged = true; v.cruise = CR_REG_ON; v.cruiseTarget = 90; v.low = true; v.pos = true;

    auto shot = [&](const char* name, Page page, const Vehicle& veh, const Media& med, Settings s, int ms) {
        Ui ui;
        static Color still[Ui::ROAD_PIXELS];
        static uint8_t mask[Ui::ROAD_PIXELS];
        static Color dry[Ui::ROAD_PIXELS];
        ui.init(bg, &r, still, dry, mask);
        ui.setPage(page);
        s.popupLights = false;
        uint32_t t = 1000;
        for (int i = 0; i <= ms / 33; i++, t += 33) ui.frame(fb[i & 1], fb[(i & 1) ^ 1], i & 1, veh, med, s, t);
        save(dir + "/" + name + ".ppm", fb[(ms / 33) & 1]);
    };
    Settings s;
    shot("1_accueil", PAGE_HOME, v, m, s, 600);
    shot("2_conduite", PAGE_DRIVE, v, m, s, 900);
    shot("3_voiture", PAGE_CAR, v, m, s, 3500);
    Vehicle d = v; d.speed = 0; d.rpm = 780; d.open[DOOR_FL] = true; d.low = false; d.handbrake = true; d.neutral = true; d.engaged = false; d.cruise = CR_OFF;
    shot("4_porte", PAGE_HOME, d, m, s, 4000);
    d.open[DOOR_RR] = true; d.open[TRUNK_OPEN] = true;
    shot("5_plusieurs", PAGE_HOME, d, m, s, 4000);
    Vehicle rev = v; rev.reverse = true; rev.speed = 3; rev.rpm = 1100; rev.brake = true; rev.engaged = false; rev.cruise = CR_OFF;
    shot("6_recul", PAGE_DRIVE, rev, m, s, 3500);
    Vehicle off; Media none;
    shot("7_sans_rien", PAGE_HOME, off, none, s, 600);
    Vehicle red = v; red.rpm = 5400;
    shot("8_shift", PAGE_DRIVE, red, m, s, 904);
    return 0;
}
