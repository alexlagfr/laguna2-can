// API de réglage et de télémétrie (routes /api/...). Sur la carte, le Wi-Fi est supprimé : il faisait
// sauter l'image. Les requêtes arrivent par le câble USB (commande série "HTTP GET /api/settings").
// L'émulateur PC garde un vrai serveur HTTP pour tester la page web/index.html.
#include "trace.h"
#include "app.h"
#include "display.h"
#include "../core/ui.h"
#include <ArduinoJson.h>
#include <string>
#ifdef EMULATEUR
#include <DNSServer.h>
#include <WebServer.h>
#include <WiFi.h>
extern const char INDEX_HTML[] asm("_binary_web_index_html_start");
#else
#include "api.h"
#define HTTP_GET API_GET
#define HTTP_POST API_POST
#define HTTP_DELETE API_DELETE
#endif

namespace web {

#ifdef EMULATEUR
static WebServer server(80);
static DNSServer dns;
#else
static Api server;
#endif

static void sendJson(JsonDocument& doc) {
    // ne pas sérialiser dans un String Arduino : le core 3.1.2 plante (strlen sur pointeur nul)
    std::string out;
    serializeJson(doc, out);
    server.send(200, "application/json", out.c_str());
}
static void ok() { server.send(200, "application/json", "{\"status\":\"ok\"}"); }
static void bad() { server.send(400, "application/json", "{\"status\":\"error\"}"); }
static bool body(JsonDocument& doc) {
    return server.hasArg("plain") && !deserializeJson(doc, server.arg("plain"));
}
template <typename T> static void take(JsonDocument& d, const char* key, T& dst, long lo, long hi) {
    if (d[key].is<long>()) dst = (T)constrain(d[key].as<long>(), lo, hi);
}

static uint16_t kbpsNow = 250;

// ------------------------------------------------------------ réglages
static void getSettings() {
    JsonDocument d;
    Locked l;
    const Settings& s = app.settings;
    d["shiftRpm"] = s.shiftRpm;
    d["warnOffset"] = s.warnOffset;
    d["redlineRpm"] = s.redlineRpm;
    d["themeIndex"] = s.theme;
    d["brightness"] = s.brightDay;
    d["brightnessLightsOn"] = s.brightNight;
    d["simulationMode"] = app.sim.active;
    d["activePage"] = app.currentPage;
    d["startPage"] = s.startPage;
    d["marginLeft"] = s.marginL;
    d["marginRight"] = s.marginR;
    d["marginTop"] = s.marginT;
    d["marginBottom"] = s.marginB;
    d["popupDoors"] = s.popupDoors;
    d["popupLights"] = s.popupLights;
    d["popupReverse"] = s.popupReverse;
    d["rearViewKmh"] = s.rearViewKmh;
    d["coldRpm"] = s.coldRpm;
    d["coldTemp"] = s.coldTemp;
    d["adviceRpm"] = s.adviceRpm;
    d["safetyAlerts"] = s.safetyAlerts;
    d["tripSummary"] = s.tripSummary;
    d["fuelUl"] = s.fuelUl;
    d["popupBelt"] = s.popupBelt;
    d["popupLock"] = s.popupLock;
    d["accentColor"] = (s.accentR << 16) | (s.accentG << 8) | s.accentB;
    d["pageMask"] = s.pageMask;
    d["topLeft"] = s.topLeft;
    d["topRight"] = s.topRight;
    d["carName"] = s.carName;
    d["shiftLights"] = s.shiftLights;
    d["popupVolume"] = s.popupVolume;
    d["roadAnim"] = s.roadAnim;
    d["tankL"] = s.tankL;
    d["fuelAmber"] = s.fuelAmber;
    d["fuelRed"] = s.fuelRed;
    d["hotTemp"] = s.hotTemp;
    d["lightsSec"] = s.lightsSec;
    d["toastSec"] = s.toastSec;
    JsonArray hs = d["homeSlots"].to<JsonArray>();
    for (uint8_t v : s.homeSlots) hs.add(v);
    JsonArray gr = d["gearRpm"].to<JsonArray>();
    for (uint16_t v : s.gearRpm) gr.add(v);
    JsonArray gs = d["gearSpeed"].to<JsonArray>();
    for (uint8_t v : GEAR_REF_SPEED) gs.add(v);
    JsonArray slots = d["gaugeSlots"].to<JsonArray>();
    for (uint8_t v : s.slots) slots.add(v);
    JsonArray sensors = d["sensors"].to<JsonArray>();
    auto addSensor = [&](int id) {
        JsonObject o = sensors.add<JsonObject>();
        o["id"] = id;
        o["name"] = sensorName(id, s);
    };
    for (int i = 0; i < S_BUILTIN_END; i++) addSensor(i);
    for (int i = 0; i < CUSTOM_COUNT; i++) if (s.custom[i].enabled) addSensor(S_CUSTOM0 + i);
    sendJson(d);
}

static void postSettings() {
    JsonDocument d;
    if (!body(d)) return bad();
    Settings copy;
    {
        Locked l;
        Settings& s = app.settings;
        take(d, "shiftRpm", s.shiftRpm, 1500, 7000);
        take(d, "warnOffset", s.warnOffset, 0, 2000);
        take(d, "redlineRpm", s.redlineRpm, 3000, 7000);
        take(d, "themeIndex", s.theme, 0, THEME_CUSTOM);
        take(d, "brightness", s.brightDay, 10, 100);
        take(d, "brightnessLightsOn", s.brightNight, 5, 100);
        take(d, "startPage", s.startPage, 0, PAGE_COUNT - 1);
        take(d, "marginLeft", s.marginL, 0, 120);
        take(d, "marginRight", s.marginR, 0, 120);
        take(d, "marginTop", s.marginT, 0, 100);
        take(d, "marginBottom", s.marginB, 0, 100);
        if (d["popupDoors"].is<bool>()) s.popupDoors = d["popupDoors"];
        if (d["popupLights"].is<bool>()) s.popupLights = d["popupLights"];
        if (d["popupReverse"].is<bool>()) s.popupReverse = d["popupReverse"];
        take(d, "rearViewKmh", s.rearViewKmh, 0, 200);
        take(d, "coldRpm", s.coldRpm, 0, 5000);
        take(d, "coldTemp", s.coldTemp, 30, 90);
        take(d, "adviceRpm", s.adviceRpm, 0, 4500);
        if (d["safetyAlerts"].is<bool>()) s.safetyAlerts = d["safetyAlerts"];
        if (d["tripSummary"].is<bool>()) s.tripSummary = d["tripSummary"];
        take(d, "fuelUl", s.fuelUl, 40, 160);
        if (d["popupBelt"].is<bool>()) s.popupBelt = d["popupBelt"];
        if (d["popupLock"].is<bool>()) s.popupLock = d["popupLock"];
        if (d["accentColor"].is<long>()) {
            long c = d["accentColor"];
            s.accentR = (c >> 16) & 255; s.accentG = (c >> 8) & 255; s.accentB = c & 255;
        }
        take(d, "pageMask", s.pageMask, 1, (1 << PAGE_COUNT) - 1);
        take(d, "topLeft", s.topLeft, 0, TL_COUNT - 1);
        take(d, "topRight", s.topRight, 0, TR_COUNT - 1);
        if (d["carName"].is<const char*>()) strlcpy(s.carName, d["carName"].as<const char*>(), sizeof s.carName);
        if (d["shiftLights"].is<bool>()) s.shiftLights = d["shiftLights"];
        if (d["popupVolume"].is<bool>()) s.popupVolume = d["popupVolume"];
        if (d["roadAnim"].is<bool>()) s.roadAnim = d["roadAnim"];
        take(d, "tankL", s.tankL, 30, 120);
        take(d, "fuelAmber", s.fuelAmber, 0, 40);
        take(d, "fuelRed", s.fuelRed, 0, 30);
        take(d, "hotTemp", s.hotTemp, 90, 130);
        take(d, "lightsSec", s.lightsSec, 0, 100);
        take(d, "toastSec", s.toastSec, 0, 100);
        JsonArray hs = d["homeSlots"];
        for (int i = 0; i < 4 && i < (int)hs.size(); i++) s.homeSlots[i] = hs[i].as<int>();
        // la page de démarrage fait toujours partie des pages parcourues
        s.pageMask |= 1 << (s.startPage % PAGE_COUNT);
        JsonArray gr = d["gearRpm"];
        for (int i = 0; i < GEAR_COUNT && i < (int)gr.size(); i++) s.gearRpm[i] = constrain(gr[i].as<int>(), 0, 7000);
        JsonArray slots = d["gaugeSlots"];
        for (int i = 0; i < 6 && i < (int)slots.size(); i++) s.slots[i] = slots[i].as<int>();
        copy = s;
    }
    store::save(copy);
    ok();
}

// Enregistre le régime actuel pour un rapport, ramené à sa vitesse de référence
static void calibrateGear() {
    int g = server.arg("g").toInt();
    if (g < 1 || g > GEAR_COUNT) return bad();
    Settings copy;
    uint16_t value = 0;
    {
        Locked l;
        Vehicle v = app.shown(millis());
        if (v.canAlive && !v.neutral && !v.reverse && v.speed >= 8 && v.rpm >= 900) {
            float rpm = v.rpm * GEAR_REF_SPEED[g - 1] / v.speed;
            if (rpm >= 500 && rpm <= 7000) value = app.settings.gearRpm[g - 1] = (uint16_t)(rpm + 0.5f);
        }
        copy = app.settings;
    }
    if (!value) return bad();
    store::save(copy);
    JsonDocument d;
    d["rpm"] = value;
    sendJson(d);
}

// ------------------------------------------------------------ télémétrie, simulation
static void getTelemetry() {
    JsonDocument d;
    Media m;
    ble::read(m);
    {
        Locked l;
        Vehicle v = app.shown(millis());
        d["can"] = v.canAlive;
        d["totalKm"] = app.totalKm;
        d["totalLitres"] = app.totalLitres;
        d["odometer"] = v.odometer;
        d["belt"] = v.beltValid ? (v.belt ? 1 : 0) : -1;
        d["locked"] = v.lockValid ? (v.locked ? 1 : 0) : -1;
        d["coolantValid"] = v.coolantValid;
        JsonObject f = d["fuel"].to<JsonObject>();
        f["levelValid"] = app.fuel.levelValid;
        f["level"] = app.fuel.level;
        f["tank"] = app.settings.tankL;
        f["flowValid"] = app.fuel.flowValid;
        f["flowLh"] = app.fuel.flowLh;
        f["l100"] = app.fuel.l100;
        f["moving"] = app.fuel.moving;
        f["range"] = app.fuel.range;
        f["tripKm"] = app.fuel.tripKm;
        f["tripLitres"] = app.fuel.tripLitres;
        f["tripMaxKmh"] = app.fuel.tripMaxKmh;
        f["tripSeconds"] = app.fuel.tripSeconds;
        d["rpm"] = v.rpm;
        d["speed"] = (int)v.speed;
        d["coolant"] = v.coolant;
        d["tps"] = v.throttle;
        d["steer"] = v.steering;
        d["cruise"] = v.cruise == CR_REG_ON || v.cruise == CR_LIM_ON;
        d["cruiseState"] = (int)v.cruise;
        d["cruisePaused"] = v.cruise == CR_REG_PAUSE || v.cruise == CR_LIM_PAUSE;
        d["cruiseSpd"] = v.cruiseTarget;
        d["page"] = app.currentPage;
        d["fps"] = app.fps;
        d["gear"] = app.gear;
        d["sim"] = app.sim.active;
        d["rec"] = app.recording;
        d["recCount"] = app.recCount;
        JsonArray c = d["custom"].to<JsonArray>();
        for (float x : v.custom) c.add(x);
        JsonObject b = d["body"].to<JsonObject>();
        b["doorFL"] = v.open[DOOR_FL];
        b["doorFR"] = v.open[DOOR_FR];
        b["doorRL"] = v.open[DOOR_RL];
        b["doorRR"] = v.open[DOOR_RR];
        b["hood"] = v.open[HOOD_OPEN];
        b["trunk"] = v.open[TRUNK_OPEN];
        b["pos"] = v.pos;
        b["low"] = v.low;
        b["high"] = v.high;
        b["fogFront"] = v.fogF;
        b["fogRear"] = v.fogR;
        b["turnL"] = v.turnL;
        b["turnR"] = v.turnR;
        b["hazard"] = v.turnL && v.turnR;
        b["handbrake"] = v.handbrake;
        b["brakePedal"] = v.brake;
        b["reverse"] = v.reverse;
        b["neutral"] = v.neutral;
        b["gearEngaged"] = v.engaged;
    }
    JsonObject med = d["media"].to<JsonObject>();
    med["connected"] = m.connected;
    med["playing"] = m.playing;
    med["title"] = m.title;
    med["artist"] = m.artist;
    med["album"] = m.album;
    med["app"] = m.app;
    med["elapsed"] = (int)m.elapsed;
    med["duration"] = (int)m.duration;
    if (m.phoneVolume >= 0) med["volume"] = (int)lroundf(m.phoneVolume * 100);
    med["clock"] = m.clockValid;
    sendJson(d);
}

static void postSimulate() {
    JsonDocument d;
    if (!body(d)) return bad();
    Locked l;
    if (d["reset"] | false) {
        app.sim.active = false;
        return ok();
    }
    Vehicle v;
    v.canAlive = true;
    v.lastFrameMs = millis();
    v.open[DOOR_FL] = d["doorFL"] | false;
    v.open[DOOR_FR] = d["doorFR"] | false;
    v.open[DOOR_RL] = d["doorRL"] | false;
    v.open[DOOR_RR] = d["doorRR"] | false;
    v.open[HOOD_OPEN] = d["hood"] | false;
    v.open[TRUNK_OPEN] = d["trunk"] | false;
    v.pos = d["pos"] | false;
    v.low = d["low"] | false;
    v.high = d["high"] | false;
    v.fogF = (d["fog"] | false) || (d["fogFront"] | false);
    v.fogR = d["fogRear"] | false;
    bool hazard = d["hazard"] | false;
    v.turnL = hazard || (d["turnL"] | false);
    v.turnR = hazard || (d["turnR"] | false);
    v.handbrake = d["handbrake"] | false;
    v.brake = d["brakePedal"] | false;
    v.reverse = d["reverse"] | false;
    v.engaged = !v.reverse && (d["speed"] | 0) > 0;
    v.neutral = !v.reverse && !v.engaged;
    v.throttle = constrain((int)(d["throttle"] | 0), 0, 100);
    v.steering = d["steer"] | 0.0f;
    v.steeringValid = true;
    v.cruise = (Cruise)constrain((int)(d["cruise"] | 0), 0, (int)CR_LIM_PAUSE);
    v.cruiseTarget = constrain((int)(d["cruiseSpd"] | 0), 0, 240);
    v.rpm = d["rpm"] | 850;
    v.speed = d["speed"] | 0;
    v.coolant = d["coolant"] | 85;
    v.rpmValid = v.speedValid = v.coolantValid = true;
    app.sim.v = v;
    app.sim.active = true;
    app.sim.until = millis() + 120000;   // retour au réel après 2 minutes sans nouvelle commande
    ok();
}

static void pageRoute() {
    int p = server.hasArg("p") ? server.arg("p").toInt() : -1;
    if (p >= 0 && p < PAGE_COUNT) app.pageRequest = p;
    JsonDocument d;
    d["page"] = p >= 0 && p < PAGE_COUNT ? p : app.currentPage;
    sendJson(d);
}

static void postTime() {
    JsonDocument d;
    if (!body(d)) return bad();
    Media m;
    ble::read(m);
    // l'heure de l'iPhone reste prioritaire
    if (!m.clockValid) ble::setClock(d["h"] | 0, d["m"] | 0, d["s"] | 0, d["day"] | 1, d["month"] | 1, d["year"] | 0);
    ok();
}

// volume de l'autoradio : {"v": 12, "max": 30}
static void postVolume() {
    JsonDocument d;
    if (!body(d)) return bad();
    int v = d["v"] | -1, mx = d["max"] | 0;
    if (v < 0 || mx <= 0 || v > mx) return bad();
    app.volume = v;
    app.volumeMax = mx;
    app.volumeSeq++;
    ok();
}

// météo du lieu actuel : {"t": 12.3, "code": 61}
static void postWeather() {
    JsonDocument d;
    if (!body(d) || !d["t"].is<float>()) return bad();
    float t = d["t"];
    if (t < -60 || t > 60) return bad();
    app.outTemp = t;
    app.outAt = millis() | 1;
    ok();
}

static void postMedia() {
    int cmd = server.arg("cmd").toInt();
    if (cmd < 0 || cmd > 6 || !ble::command(cmd)) return bad();
    ok();
}

// ------------------------------------------------------------ CAN
static void canStatus() {
    JsonDocument d;
    d["baud"] = kbpsNow * 1000;
    d["listenOnly"] = true;
    d["state"] = canbus::state();
    d["busErr"] = canbus::errors();
    d["frames"] = app.totalFrames;
    d["fps"] = app.fps;
    sendJson(d);
}

static void canConfig() {
    int k = server.arg("kbps").toInt();
    if (k != 125 && k != 250 && k != 500) return bad();
    kbpsNow = k;
    canbus::restart(k);    // non mémorisé : 250 kbit/s au prochain démarrage
    ok();
}

static void hexBytes(char* out, const uint8_t* d, int n) {
    out[0] = 0;
    for (int i = 0; i < n; i++) sprintf(out + i * 2, "%02X", d[i]);
}

static void getSniffer() {
    String out;
    out.reserve(12000);
    uint32_t now = millis();
    {
        Locked l;
        const Sniffer& sn = *app.sniffer;
        out = "{\"phase\":" + String((int)sn.phase) + ",\"entries\":[";
        for (int i = 0; i < sn.count; i++) {
            const SniffEntry& e = sn.e[i];
            char data[17], noise[17], act[17], buf[200];
            hexBytes(data, e.data, e.dlc);
            hexBytes(noise, e.noise, e.dlc);
            hexBytes(act, e.act, e.dlc);
            int n = snprintf(buf, sizeof buf, "%s{\"id\":%lu,\"n\":%lu,\"dt\":%lu,\"data\":\"%s\",\"noise\":\"%s\",\"act\":\"%s\",\"age\":[",
                             i ? "," : "", (unsigned long)e.id, (unsigned long)e.count, (unsigned long)e.interval, data, noise, act);
            for (int b = 0; b < e.dlc; b++) {
                long age = e.changedAt[b] ? (long)(now - e.changedAt[b]) : -1;
                n += snprintf(buf + n, sizeof buf - n, "%s%ld", b ? "," : "", age > 60000 ? 60000L : age);
            }
            out += buf;
            out += "]}";
        }
    }
    out += "]}";
    server.send(200, "application/json", out);
}

static void postLearn() {
    String p = server.arg("phase");
    Locked l;
    if (p == "noise") app.sniffer->learn(LEARN_NOISE);
    else if (p == "action") app.sniffer->learn(LEARN_ACTION);
    else app.sniffer->learn(LEARN_OFF);
    ok();
}

// ------------------------------------------------------------ boîte noire
static void postRec() {
    Locked l;
    if (server.arg("on") == "1") {
        if (!app.rec) return bad();
        app.recCount = 0;
        app.recStart = millis();
        app.recording = true;
    } else {
        app.recording = false;
    }
    ok();
}

static void getRec() {
    app.recording = false;
    uint32_t n = app.recCount;
    server.sendHeader("Content-Disposition", "attachment; filename=boite_noire_laguna.log");
    server.setContentLength(CONTENT_LENGTH_UNKNOWN);
    server.send(200, "text/plain", "");
    String chunk;
    chunk.reserve(4200);
    for (uint32_t i = 0; i < n; i++) {
        const RecEntry& r = app.rec[i];
        char line[64];
        int p = snprintf(line, sizeof line, "%lu %03X", (unsigned long)r.ms, r.id);
        for (int b = 0; b < r.dlc; b++) p += snprintf(line + p, sizeof line - p, " %02X", r.data[b]);
        chunk += line;
        chunk += '\n';
        if (chunk.length() > 4000) { server.sendContent(chunk); chunk = ""; }
    }
    if (chunk.length()) server.sendContent(chunk);
    server.sendContent("");
}

// ------------------------------------------------------------ capteurs personnalisés
static void getChannels() {
    JsonDocument d;
    JsonArray a = d.to<JsonArray>();
    Locked l;
    for (int i = 0; i < CUSTOM_COUNT; i++) {
        const CustomChannel& c = app.settings.custom[i];
        JsonObject o = a.add<JsonObject>();
        o["idx"] = i;
        o["enabled"] = c.enabled;
        o["name"] = c.name;
        o["unit"] = c.unit;
        o["canId"] = c.id;
        o["byteOffset"] = c.offset;
        o["dataType"] = c.type;
        o["factor"] = c.factor;
        o["offset"] = c.add;
        o["minVal"] = c.min;
        o["maxVal"] = c.max;
        o["value"] = app.vehicle.custom[i];
        o["valid"] = app.vehicle.customValid[i];
    }
    sendJson(d);
}

static void postChannel() {
    JsonDocument d;
    if (!body(d)) return bad();
    int i = d["idx"] | -1;
    if (i < 0 || i >= CUSTOM_COUNT) return bad();
    Settings copy;
    {
        Locked l;
        CustomChannel& c = app.settings.custom[i];
        c = CustomChannel();
        c.enabled = true;
        strlcpy(c.name, d["name"] | "Perso", sizeof c.name);
        strlcpy(c.unit, d["unit"] | "", sizeof c.unit);
        c.id = d["canId"] | 0;
        c.offset = constrain((int)(d["byteOffset"] | 0), 0, 7);
        c.type = constrain((int)(d["dataType"] | 0), 0, 4);
        c.factor = d["factor"] | 1.0f;
        c.add = d["offset"] | 0.0f;
        c.min = d["minVal"] | 0.0f;
        c.max = d["maxVal"] | 100.0f;
        app.vehicle.customValid[i] = false;
        int slot = d["assignedSlot"] | -1;
        if (slot >= 0 && slot < 6) app.settings.slots[slot] = S_CUSTOM0 + i;
        copy = app.settings;
    }
    store::save(copy);
    ok();
}

static void deleteChannel() {
    int i = server.arg("idx").toInt();
    if (!server.hasArg("idx") || i < 0 || i >= CUSTOM_COUNT) return bad();
    Settings copy;
    {
        Locked l;
        app.settings.custom[i] = CustomChannel();
        for (uint8_t& s : app.settings.slots)
            if (s == S_CUSTOM0 + i) s = S_NONE;
        copy = app.settings;
    }
    store::save(copy);
    ok();
}

// ------------------------------------------------------------ copie d'écran (BMP 512x300)
#ifdef EMULATEUR
static void getScreen() {
    const int W = 512, H = 300, ROW = W * 3;
    uint8_t head[54] = {'B', 'M'};
    auto put = [&](int off, uint32_t v) { memcpy(head + off, &v, 4); };
    put(2, 54 + ROW * H);
    put(10, 54);
    put(14, 40);
    put(18, W);
    put(22, (uint32_t)-H);
    head[26] = 1;
    head[28] = 24;
    server.setContentLength(54 + ROW * H);
    server.send(200, "image/bmp", "");
    server.sendContent((const char*)head, 54);
    const uint16_t* fb = display::buffer(display::backIndex() ^ 1);
    static uint8_t row[ROW];
    for (int y = 0; y < H; y++) {
        for (int x = 0; x < W; x++) {
            uint16_t c = fb[y * 2 * 1024 + x * 2];
            row[x * 3] = (c & 31) << 3;
            row[x * 3 + 1] = ((c >> 5) & 63) << 2;
            row[x * 3 + 2] = (c >> 11) << 3;
        }
        server.sendContent((const char*)row, ROW);
    }
}
#endif

#ifdef EMULATEUR
static void root() { server.send_P(200, "text/html; charset=utf-8", INDEX_HTML); }

static void task(void*) {
    for (;;) {
        dns.processNextRequest();
        server.handleClient();
        vTaskDelay(pdMS_TO_TICKS(5));
    }
}
#else
int request(const char* method, const char* target, const char* body, std::string& out) {
    if (strcmp(target, "/api/telemetry") != 0) trace("api %s %s", method, target);
    int code = server.handle(method, target, body);
    out = server.body();
    return code;
}
#endif

void begin() {
#ifdef EMULATEUR
    WiFi.persistent(false);
    WiFi.mode(WIFI_AP);
    dns.start(53, "*", WiFi.softAPIP());
    server.on("/", HTTP_GET, root);
#endif
    server.on("/api/settings", HTTP_GET, getSettings);
    server.on("/api/settings", HTTP_POST, postSettings);
    server.on("/api/telemetry", HTTP_GET, getTelemetry);
    server.on("/api/trip/reset", HTTP_POST, [] { app.totalReset = true; ok(); });
    server.on("/api/gear/calibrate", HTTP_POST, calibrateGear);
    server.on("/api/body/simulate", HTTP_POST, postSimulate);
    server.on("/api/page", pageRoute);
    server.on("/api/time", HTTP_POST, postTime);
    server.on("/api/media", HTTP_POST, postMedia);
    server.on("/api/volume", HTTP_POST, postVolume);
    server.on("/api/weather", HTTP_POST, postWeather);
    server.on("/api/can/status", HTTP_GET, canStatus);
    server.on("/api/can/config", HTTP_POST, canConfig);
    server.on("/api/can/reset", HTTP_POST, [] { canbus::restart(kbpsNow); ok(); });
    server.on("/api/can/sniffer", HTTP_GET, getSniffer);
    server.on("/api/can/learn", HTTP_POST, postLearn);
    server.on("/api/can/clear", HTTP_POST, [] { Locked l; app.sniffer->clear(); ok(); });
    server.on("/api/rec", HTTP_POST, postRec);
    server.on("/api/rec.log", HTTP_GET, getRec);
    server.on("/api/custom_channels", HTTP_GET, getChannels);
    server.on("/api/custom_channels", HTTP_POST, postChannel);
    server.on("/api/custom_channels", HTTP_DELETE, deleteChannel);
#ifdef EMULATEUR
    server.on("/screen.bmp", HTTP_GET, getScreen);
    server.onNotFound(root);   // portail captif
    server.begin();
    xTaskCreatePinnedToCore(task, "web", 8192, nullptr, 2, nullptr, 0);
#endif
}

}  // namespace web
