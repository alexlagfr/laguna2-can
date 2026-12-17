#include "ota.h"
#include "trace.h"
#include <Update.h>
#include "mbedtls/base64.h"
#include "esp_rom_crc.h"

namespace ota {
namespace {
bool running = false;
size_t total = 0, done = 0;
uint32_t lastData = 0;
uint8_t buf[4096];
}

// une mise à jour qui ne reçoit plus rien depuis 10 s est abandonnée (l'écran reprend normalement)
bool active() {
    if (running && millis() - lastData > 10000) {
        Update.abort();
        running = false;
        trace("ota abandonnée");
        Serial.println("[OTA] erreur abandonnée (plus de données)");
    }
    return running;
}

static void fail(const char* why) {
    Serial.printf("[OTA] erreur %s\n", why);
    trace("ota erreur %s", why);
    if (running) Update.abort();
    running = false;
}

bool command(const String& line) {
    if (line.startsWith("OTA")) lastData = millis();
    // OTAD <position> <crc32> <base64> : un bloc abîmé, perdu ou en double est ignoré ;
    // la réponse donne toujours la position attendue, l'appli renvoie à partir de là
    if (line.startsWith("OTAD ")) {
        if (!running) { fail("pas commencée"); return true; }
        int a = line.indexOf(' ', 5), b = a > 0 ? line.indexOf(' ', a + 1) : -1;
        if (b < 0) { Serial.printf("[OTA] ok %u\n", (unsigned)done); return true; }
        size_t at = strtoul(line.c_str() + 5, nullptr, 10);
        uint32_t crc = strtoul(line.c_str() + a + 1, nullptr, 16);
        size_t n = 0;
        const char* b64 = line.c_str() + b + 1;
        bool good = at == done &&
            mbedtls_base64_decode(buf, sizeof buf, &n, (const unsigned char*)b64, strlen(b64)) == 0 &&
            n > 0 && done + n <= total && esp_rom_crc32_le(0, buf, n) == crc;
        if (good) {
            if (Update.write(buf, n) != n) { fail(Update.errorString()); return true; }
            done += n;
        }
        Serial.printf("[OTA] ok %u\n", (unsigned)done);
        return true;
    }
    if (line.startsWith("OTA ")) {
        int sp = line.indexOf(' ', 4);
        total = line.substring(4, sp).toInt();
        String md5 = sp > 0 ? line.substring(sp + 1) : "";
        md5.trim();
        if (running) Update.abort();
        running = false;
        done = 0;
        if (total == 0 || !Update.begin(total, U_FLASH)) { fail(Update.errorString()); return true; }
        if (md5.length() == 32) Update.setMD5(md5.c_str());
        running = true;
        trace("ota début %u", (unsigned)total);
        Serial.printf("[OTA] prêt %u\n", (unsigned)total);
        return true;
    }
    if (line == "OTAEND") {
        if (!running) { fail("pas commencée"); return true; }
        if (done != total) { fail("taille"); return true; }
        if (!Update.end(true)) { fail(Update.errorString()); return true; }
        running = false;
        Serial.println("[OTA] fini, redémarrage");
        Serial.flush();
        delay(200);
        ESP.restart();
        return true;
    }
    return false;
}
}
