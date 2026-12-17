#include "trace.h"
#include "display.h"
#include <Arduino.h>
#include <stdarg.h>
#include <string.h>

namespace {
struct Ev { uint32_t ms; char what[40]; };
const int N = 64;
Ev ring[N];
volatile uint32_t count = 0;
#ifdef EMULATEUR
#define LOCK (void)0   // diagnostic seulement : pas de verrou sur PC
#else
portMUX_TYPE mux = portMUX_INITIALIZER_UNLOCKED;
struct Crit { Crit() { portENTER_CRITICAL(&mux); } ~Crit() { portEXIT_CRITICAL(&mux); } };
#define LOCK Crit c_
#endif
}

void trace(const char* fmt, ...) {
    char buf[40];
    va_list ap;
    va_start(ap, fmt);
    vsnprintf(buf, sizeof buf, fmt, ap);
    va_end(ap);
    LOCK;
    Ev& e = ring[count % N];
    e.ms = millis();
    memcpy(e.what, buf, sizeof buf);
    count = count + 1;
}

void traceDump() {
    uint32_t now = millis();
    uint32_t slow[48];
    int n = display::slowTimes(slow, 48);
    Serial.printf("[LENTES] %d horodatées (s avant maintenant) :", n);
    for (int i = 0; i < n; i++) Serial.printf(" %.1f", (now - slow[i]) / 1000.0f);
    Serial.println();
    uint32_t c = count;
    for (uint32_t i = c > N ? c - N : 0; i < c; i++) {
        Ev e;
        { LOCK; e = ring[i % N]; }
        if (now - e.ms > 600000) continue;
        Serial.printf("[EVT] -%.1fs %s\n", (now - e.ms) / 1000.0f, e.what);
    }
}
