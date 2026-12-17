// CAN : ÉCOUTE SEULE. Ce fichier ne contient volontairement aucune émission
// (des requêtes de diagnostic ont déjà bloqué le combiné en « NO PROG »).
#include "app.h"
#include "display.h"
#include "driver/twai.h"

namespace canbus {

static volatile uint16_t wantedKbps = 250;
static volatile bool restartAsked = false;

static void install(uint16_t kbps) {
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(GPIO_NUM_20, GPIO_NUM_19, TWAI_MODE_LISTEN_ONLY);
    g.rx_queue_len = 128;
    g.tx_queue_len = 0;
    twai_timing_config_t t250 = TWAI_TIMING_CONFIG_250KBITS(), t125 = TWAI_TIMING_CONFIG_125KBITS(),
                         t500 = TWAI_TIMING_CONFIG_500KBITS();
    twai_timing_config_t t = kbps == 125 ? t125 : (kbps == 500 ? t500 : t250);
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    esp_err_t err = twai_driver_install(&g, &t, &f);
    if (err == ESP_OK) err = twai_start();
    Serial.printf("[CAN] %u kbps, écoute seule : %s\n", kbps, esp_err_to_name(err));
}

static void task(void*) {
    install(wantedKbps);
    uint32_t windowStart = millis(), window = 0;
    for (;;) {
        if (restartAsked) {
            restartAsked = false;
            twai_stop();
            twai_driver_uninstall();
            install(wantedKbps);
        }
        twai_message_t msg;
        esp_err_t got = twai_receive(&msg, pdMS_TO_TICKS(50));
        uint32_t now = millis();
        {
            Locked l;
            while (got == ESP_OK) {
                if (!msg.extd && !msg.rtr) {
                    uint8_t dlc = msg.data_length_code > 8 ? 8 : msg.data_length_code;
                    app.totalFrames++;
                    window++;
                    if (app.decoder.frame(app.vehicle, app.settings, msg.identifier, dlc, msg.data, now)) app.buttonPressed = true;
                    bool changed = app.sniffer->add(msg.identifier, dlc, msg.data, now);
                    if (changed && app.recording && app.recCount < app.recCap) {
                        RecEntry& r = app.rec[app.recCount++];
                        r.ms = now - app.recStart;
                        r.id = msg.identifier;
                        r.dlc = dlc;
                        memcpy(r.data, msg.data, 8);
                    }
                    if (changed && app.serialDump) {
                        Serial.printf("%lu %03lX", now, msg.identifier);
                        for (int i = 0; i < dlc; i++) Serial.printf(" %02X", msg.data[i]);
                        Serial.println();
                    }
                }
                got = twai_receive(&msg, 0);
            }
            // rythme réel des clignotants, pour le vérifier en branchant un PC
            static bool wasL = false, wasR = false;
            if (app.vehicle.turnL != wasL || app.vehicle.turnR != wasR) {
                wasL = app.vehicle.turnL;
                wasR = app.vehicle.turnR;
                Serial.printf("[CLIGNO] %lu G=%d D=%d\n", now, wasL, wasR);
            }
            app.decoder.timeout(app.vehicle, now);
            if (now - windowStart >= 1000) {
                app.fps = window;
                window = 0;
                windowStart = now;
            }
        }
        twai_status_info_t st;
        if (twai_get_status_info(&st) == ESP_OK) {
            if (st.state == TWAI_STATE_BUS_OFF) twai_initiate_recovery();
            else if (st.state == TWAI_STATE_STOPPED) twai_start();
        }
    }
}

void begin(uint16_t kbps) {
    io::pin(5, true);   // multiplexeur de la carte : GPIO19/20 vers le transceiver CAN
    delay(20);
    wantedKbps = kbps;
    xTaskCreatePinnedToCore(task, "can", 4096, nullptr, 6, nullptr, 1);
}

void restart(uint16_t kbps) {
    wantedKbps = kbps;
    restartAsked = true;
}

const char* state() {
    twai_status_info_t st;
    if (twai_get_status_info(&st) != ESP_OK) return "STOPPED";
    switch (st.state) {
        case TWAI_STATE_RUNNING: return "RUNNING";
        case TWAI_STATE_BUS_OFF: return "BUS_OFF";
        case TWAI_STATE_RECOVERING: return "RECOVERING";
        default: return "STOPPED";
    }
}

uint32_t errors() {
    twai_status_info_t st;
    return twai_get_status_info(&st) == ESP_OK ? st.bus_error_count : 0;
}

}  // namespace canbus
