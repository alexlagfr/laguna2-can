// Laguna Cockpit — Waveshare ESP32-S3 7" dans une Renault Laguna II.
#include <Arduino.h>
#ifdef EMULATEUR
#include <WiFi.h>
#endif
#include "esp_heap_caps.h"
#include "app.h"
#include "display.h"
#include "trace.h"
#ifndef EMULATEUR
#include "ota.h"
#endif
#include "../core/ui.h"
#ifdef EMULATEUR
#include "emu.h"      // simulateur PC : tools/emulateur
#endif

App app;

static CarRenderer renderer;
static Ui ui;
static uint16_t* bgBuf;
static uint32_t renderMax = 0;

static void* psram(size_t n) { return heap_caps_malloc(n, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT); }

// Bandes de travail de la 3D, une par cœur. En PSRAM : la RAM interne est réservée à l'affichage,
// au Bluetooth et au Wi-Fi (40 Ko de bandes en interne faisaient redémarrer la carte).
#define BAND_PX 8192

static TaskHandle_t worker, waiter;
static CarRenderer* jobOwner;
static CarRenderer::Job jobFn;
static void renderWorker(void*) {
    for (;;) {
        ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
        (jobOwner->*jobFn)(1, 2);
        xTaskNotifyGive(waiter);
    }
}
static void renderParallel(CarRenderer* r, CarRenderer::Job job) {
    jobOwner = r;
    jobFn = job;
    waiter = xTaskGetCurrentTaskHandle();
    xTaskNotifyGive(worker);
    (r->*job)(0, 2);
    ulTaskNotifyTake(pdTRUE, portMAX_DELAY);
}

void setup() {
    traceHook = [](const char* w) { trace("%s", w); };
    trace("démarrage");
    Serial.setRxBufferSize(8192);   // commandes du simulateur PC et blocs de mise à jour (4 Ko)     // les commandes du simulateur PC sont longues
    Serial.setTxBufferSize(4096);     // réponses JSON à l'autoradio sans bloquer l'affichage
    Serial.begin(921600);
    // vider la file matérielle (128 octets) tôt : la copie vers l'écran peut retarder l'interruption de 1 ms
    Serial.setRxFIFOFull(16);
    delay(200);
    Serial.println("\n=== Laguna Cockpit ===");
    // les petites allocations courantes (texte, JSON) vont aussi en PSRAM
    heap_caps_malloc_extmem_enable(256);

    app.lock = xSemaphoreCreateMutex();
    app.sniffer = (Sniffer*)psram(sizeof(Sniffer));
    new (app.sniffer) Sniffer();
    app.recCap = 120000;
    app.rec = (RecEntry*)psram(app.recCap * sizeof(RecEntry));
    if (!app.rec) app.recCap = 0;
    store::load(app.settings);

    // La dalle d'abord : ses tampons demandent deux gros blocs de RAM interne d'un seul tenant
    io::begin();
    if (!display::begin()) Serial.println("[ECRAN] échec d'initialisation");
    ble::begin();
    web::begin();

    bgBuf = (uint16_t*)psram(SCREEN_W * SCREEN_H * 2);
    // bande du second cœur en RAM interne (sans Wi-Fi il y a la place) : ses accès ne gênent plus l'affichage
#ifndef EMULATEUR
    void* lane1 = heap_caps_get_free_size(MALLOC_CAP_INTERNAL) > 32768 + BAND_PX * 4
        ? heap_caps_malloc(BAND_PX * 4, MALLOC_CAP_INTERNAL | MALLOC_CAP_8BIT) : nullptr;
#else
    void* lane1 = nullptr;
#endif
    Serial.printf("[3D] bande du second coeur en %s\n", lane1 ? "RAM interne" : "PSRAM");
    renderer.init(psram(BAND_PX * 4), lane1 ? lane1 : psram(BAND_PX * 4), BAND_PX, psram(CarRenderer::workSize()));
    xTaskCreatePinnedToCore(renderWorker, "rendu", 6144, nullptr, 1, &worker, 0);
    renderer.parallel = renderParallel;
    ui.init(bgBuf, &renderer, (uint16_t*)psram(Ui::ROAD_PIXELS * 2), (uint16_t*)psram(Ui::ROAD_PIXELS * 2),
            (uint8_t*)psram(Ui::ROAD_PIXELS));
    ui.setPage((Page)(app.settings.startPage % PAGE_COUNT));
    {
        TripMemory mem;
        store::loadTrip(mem);
        ui.helper().restore(mem);
    }

    canbus::begin(250);
    trace("démarrage fini");
    Serial.printf("[OK] prêt. RAM libre %u, PSRAM libre %u\n", ESP.getFreeHeap(), ESP.getFreePsram());
}

// Commandes de test sur le port série
static void screenshot() {
    static const char* B64 = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
    const uint16_t* fb = display::buffer(display::backIndex() ^ 1);
    Serial.println("SHOT 512 300");
    for (int y = 0; y < 300; y++) {
        uint8_t raw[1024];
        for (int x = 0; x < 512; x++) {
            uint16_t c = fb[y * 2 * SCREEN_W + x * 2];
            raw[x * 2] = c & 255;
            raw[x * 2 + 1] = c >> 8;
        }
        char line[1400];
        int o = 0;
        for (int i = 0; i < 1024; i += 3) {
            uint32_t v = raw[i] << 16 | (i + 1 < 1024 ? raw[i + 1] << 8 : 0) | (i + 2 < 1024 ? raw[i + 2] : 0);
            line[o++] = B64[v >> 18];
            line[o++] = B64[(v >> 12) & 63];
            line[o++] = B64[(v >> 6) & 63];
            line[o++] = B64[v & 63];
        }
        line[o] = 0;
        Serial.println(line);
    }
    Serial.println("SHOT END");
}

// Requête sur l'API par le câble USB : "HTTP POST /api/settings {...}" -> "[HTTP] POST /api/settings -> 200 | n octets | {...}"
static void httpTest(const String& args) {
    int a = args.indexOf(' '), b = args.indexOf(' ', a + 1);
    String method = args.substring(0, a);
    String path = b < 0 ? args.substring(a + 1) : args.substring(a + 1, b);
    String body = b < 0 ? String("") : args.substring(b + 1);
#ifdef EMULATEUR
    WiFiClient c;
    if (!c.connect(IPAddress(127, 0, 0, 1), 80, 2000)) { Serial.println("[HTTP] connexion impossible"); return; }
    c.printf("%s %s HTTP/1.1\r\nHost: carte\r\nConnection: close\r\nContent-Type: application/json\r\nContent-Length: %u\r\n\r\n%s",
             method.c_str(), path.c_str(), body.length(), body.c_str());
    c.stop();
#else
    std::string out;
    int code = web::request(method.c_str(), path.c_str(), body.c_str(), out);
    Serial.printf("[HTTP] %s %s -> %d | %u octets | ", method.c_str(), path.c_str(), code, (unsigned)out.size());
    Serial.write((const uint8_t*)out.data(), out.size());
    Serial.println();
#endif
}

static void command(String line) {
    line.trim();
#ifndef EMULATEUR
    if (ota::command(line)) return;
#endif
    if (line == "REBOOT") {
        Serial.println("[REBOOT] redémarrage de l'écran");
        Serial.flush();
        delay(100);
        ESP.restart();
    }
    line.trim();
    if (line.startsWith("HTTP ")) { httpTest(line.substring(5)); return; }
    line.toUpperCase();
    if (line.startsWith("PAGE ")) app.pageRequest = line.substring(5).toInt();
    else if (line == "SHOT") screenshot();
    else if (line.startsWith("PCLK ")) {
        int mhz = line.substring(5).toInt();
        bool done = mhz >= 12 && mhz <= 30 && display::setPixelClock(mhz * 1000000u);
        Serial.printf("[LCD] horloge %d MHz : %s\n", mhz, done ? "ok" : "refusée");
    } else if (line == "DUMP") app.serialDump = !app.serialDump;
    else if (line == "STAT") {
        Serial.printf("[STAT] ram=%u min=%u psram=%u trames=%u fps_can=%u rendu_max=%ums\n", ESP.getFreeHeap(), ESP.getMinFreeHeap(),
                      ESP.getFreePsram(), app.totalFrames, app.fps, renderMax);
        renderMax = 0;
        uint32_t late, gap, copy, slow, avg;
        display::health(late, gap, copy, slow, avg);
        Serial.printf("[LCD] retards=%u pire_ecart=%uus copie moy=%uus pire=%uus lentes=%u\n", late, gap, avg, copy, slow);
        uint32_t g[8];
        int n = display::lastGlitches(g, 8);
        uint32_t now = millis();
        Serial.printf("[LCD] maintenant=%us derniers_rates_il_y_a=", now / 1000);
        for (int i = 0; i < n; i++) Serial.printf("%s%.1fs", i ? "," : "", (now - g[i]) / 1000.0f);
        Serial.printf("\n[FLASH] trajets_ecrits=%u dernier_il_y_a=%.1fs\n", store::tripSaves,
                      store::lastTripSave ? (now - store::lastTripSave) / 1000.0f : -1.0f);
        traceDump();
    } else if (line.startsWith("SIM")) {
        Locked l;
        if (line == "SIM OFF") { app.sim.active = false; return; }
        if (!app.sim.active) {
            app.sim.v = Vehicle();
            app.sim.v.canAlive = app.sim.v.rpmValid = app.sim.v.speedValid = app.sim.v.coolantValid = true;
            app.sim.v.rpm = 850;
            app.sim.v.coolant = 85;
        }
        Vehicle& v = app.sim.v;
        const char* names[] = {"FL", "FR", "RL", "RR", "HOOD", "TRUNK"};
        for (int i = 0; i < OPENING_COUNT; i++)
            if (line.endsWith(names[i])) v.open[i] = !v.open[i];
        if (line.endsWith("LOW")) v.low = !v.low;
        if (line.endsWith("FOG")) v.fogF = !v.fogF;
        if (line.endsWith("REV")) v.reverse = !v.reverse;
        app.sim.active = true;
        app.sim.until = millis() + 120000;
    }
}

void loop() {
    static uint32_t lastFrame = 0;
    static int bright = -1;
    uint32_t now = millis();
    // Bluetooth qui se connecte : le bus mémoire est chargé, on ralentit l'affichage (copies plus tolérantes)
#ifndef EMULATEUR
    {
        static bool slowClock = false;
        static uint32_t calmSince = 0;
        bool busy = ble::busy();
        if (busy) calmSince = now;
        if (busy && !slowClock && display::setPixelClock(15000000)) { slowClock = true; trace("horloge 15 MHz"); }
        if (!busy && slowClock && now - calmSince > 2000 && display::setPixelClock(21000000)) { slowClock = false; trace("horloge 21 MHz"); }
    }
#endif
#ifndef EMULATEUR
    ota::active();   // abandon d'une mise à jour interrompue
#endif
    if (Serial.available()) command(Serial.readStringUntil('\n'));
    // pendant une mise à jour : on vide la file sans attendre l'image suivante
#ifndef EMULATEUR
    for (uint32_t t = millis(); ota::active() && millis() - t < 300;)
        if (Serial.available()) command(Serial.readStringUntil('\n'));
#endif
    if (now - lastFrame < 33) {
        delay(2);
        return;
    }
    lastFrame = now;

    if (app.pageRequest >= 0) {
        ui.setPage((Page)(app.pageRequest % PAGE_COUNT));
        app.pageRequest = -1;
    }
    if (app.buttonPressed) {
        app.buttonPressed = false;
        ui.buttonPressed();
    }

    static Vehicle v;
    static Settings s;
    static Media m;
    {
        Locked l;
        v = app.shown(now);
        s = app.settings;
    }
    static GearEstimator gears;
    v.gear = gears.update(v, s, now);
    app.gear = v.gear;
    ble::read(m);
    m.volume = app.volume; m.volumeMax = app.volumeMax; m.volumeSeq = app.volumeSeq;
    m.outValid = app.outAt && millis() - app.outAt < 2 * 3600000u;   // au-delà de 2 h sans nouvelle : on n'affiche plus
    m.outTemp = app.outTemp;

    int back = display::backIndex();
#ifdef EMULATEUR
    emu::debutImage();
#endif
    uint32_t t0 = millis();
    bool changed = ui.frame(display::buffer(back), display::buffer(back ^ 1), back, v, m, s, now);
    uint32_t took = millis() - t0;
    if (took > renderMax) renderMax = took;
    if (changed) display::present();
#ifdef EMULATEUR
    emu::finImage(changed);
#endif
    app.currentPage = ui.getPage();
    if (app.totalReset) {
        app.totalReset = false;
        ui.helper().resetTotal();
    }
    display::resyncIfNeeded();
    if (ui.helper().wantSave(now)) store::saveTrip(ui.helper().memory());
    app.totalKm = ui.helper().totalKm;
    app.totalLitres = ui.helper().totalLitres;
    {
        const Assist& h = ui.helper();
        auto& f = app.fuel;
        f.levelValid = h.levelValid; f.level = h.level;
        f.flowValid = h.flowValid; f.flowLh = h.flowLh; f.l100 = h.l100; f.moving = h.moving;
        f.range = h.range();
        f.tripKm = h.trip.km; f.tripLitres = h.trip.litres; f.tripMaxKmh = h.trip.maxKmh; f.tripSeconds = h.trip.seconds;
    }

    int want = v.anyLight() ? s.brightNight : s.brightDay;
    if (want != bright) {
        bright = want;
        io::backlight(want);
    }
}
