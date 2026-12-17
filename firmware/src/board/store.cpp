// Réglages en NVS ; reprend ceux de l'ancien firmware au premier démarrage.
#include "trace.h"
#include "app.h"
#include <Preferences.h>
#include "display.h"

namespace store {

void save(const Settings& s) {
    Preferences p;
    if (!p.begin("cockpit", false)) return;
    display::waitBlank();
    trace("flash : réglages");
    p.putBytes("cfg", &s, sizeof(s));
    p.end();
    display::resyncAfterFlash();
}

static void importOld(Settings& s) {
    Preferences p;
    if (!p.begin("laguna_s3", true)) return;
    s.shiftRpm = p.getUShort("shiftRpm", s.shiftRpm);
    s.warnOffset = p.getUShort("warnOffset", s.warnOffset);
    s.redlineRpm = p.getUShort("redlineRpm", s.redlineRpm);
    s.theme = p.getUChar("theme", s.theme) % THEME_COUNT;
    s.brightDay = p.getUChar("bright", s.brightDay);
    s.brightNight = p.getUChar("bright_lights", s.brightNight);
    s.marginL = p.getUChar("m_left", s.marginL);
    s.marginR = p.getUChar("m_right", s.marginR);
    s.marginT = p.getUChar("m_top", s.marginT);
    s.marginB = p.getUChar("m_bot", s.marginB);
    for (int i = 0; i < CUSTOM_COUNT; i++) {
        char k[16];
        auto key = [&](const char* suffix) { snprintf(k, sizeof k, "c%d_%s", i, suffix); return k; };
        if (!p.getBool(key("en"), false) || p.getUChar(key("st"), 0) != 0) continue;   // PID OBD2 abandonnés
        CustomChannel& c = s.custom[i];
        c.enabled = true;
        strlcpy(c.name, p.getString(key("nm"), "").c_str(), sizeof c.name);
        strlcpy(c.unit, p.getString(key("un"), "").c_str(), sizeof c.unit);
        c.id = p.getUInt(key("id"), 0);
        c.offset = p.getUChar(key("off"), 0);
        c.type = p.getUChar(key("dt"), 0);
        c.factor = p.getFloat(key("fc"), 1);
        c.add = p.getFloat(key("of"), 0);
        c.min = p.getFloat(key("mn"), 0);
        c.max = p.getFloat(key("mx"), 100);
    }
    p.end();
}

void load(Settings& s) {
    Preferences p;
    bool ok = false;
    if (p.begin("cockpit", true)) {
        Settings tmp;
        // un enregistrement plus ancien est plus court : les réglages ajoutés gardent leur valeur d'usine
        size_t len = p.getBytesLength("cfg");
        if (len >= offsetof(Settings, gearRpm) && len <= sizeof(tmp)) {
            uint8_t raw[sizeof(Settings)];
            p.getBytes("cfg", raw, len);
            // on ne reprend que les champs que l'enregistrement connaissait
            static_assert(offsetof(Settings, rearViewKmh) == offsetof(Settings, gearRpm) + sizeof(tmp.gearRpm), "format");
            // taille d'un enregistrement dont le dernier réglage était rearViewKmh
            const size_t rearEra = (offsetof(Settings, rearViewKmh) + 1 + alignof(Settings) - 1) / alignof(Settings) * alignof(Settings);
            static_assert(sizeof(Settings) > rearEra, "format");
            const size_t assistEra = (offsetof(Settings, tripSummary) + 1 + alignof(Settings) - 1) / alignof(Settings) * alignof(Settings);
            static_assert(sizeof(Settings) > assistEra, "format");
            // taille d'un enregistrement dont le dernier réglage était popupLock (avant la personnalisation)
            const size_t lockEra = (offsetof(Settings, popupLock) + 1 + alignof(Settings) - 1) / alignof(Settings) * alignof(Settings);
            static_assert(sizeof(Settings) > lockEra, "format");
            size_t known = len >= sizeof(tmp) ? sizeof(tmp)
                         : len >= lockEra ? offsetof(Settings, accentR)
                         : len >= assistEra ? offsetof(Settings, fuelUl)
                         : len >= rearEra ? offsetof(Settings, coldRpm)
                         : len >= offsetof(Settings, rearViewKmh) ? offsetof(Settings, rearViewKmh)
                                                                  : offsetof(Settings, gearRpm);
            memcpy(&tmp, raw, known);
            if (tmp.version == SETTINGS_VERSION) { s = tmp; ok = true; }
        }
        p.end();
    }
    if (!ok) {
        importOld(s);
        save(s);
    }
}

void loadTrip(TripMemory& m) {
    Preferences p;
    if (!p.begin("cockpit", true)) return;
    if (p.getBytesLength("trip") == sizeof m) p.getBytes("trip", &m, sizeof m);
    p.end();
}

uint32_t lastTripSave = 0, tripSaves = 0;

void saveTrip(const TripMemory& m) {
    Preferences p;
    if (!p.begin("cockpit", false)) return;
    display::waitBlank();
    trace("flash : trajet");
    p.putBytes("trip", &m, sizeof m);
    lastTripSave = millis();
    display::resyncAfterFlash();
    tripSaves++;
    p.end();
}

}  // namespace store
