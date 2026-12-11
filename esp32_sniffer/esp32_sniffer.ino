// Renifleur CAN pour Renault Laguna II, en ÉCOUTE SEULE : il n'émet jamais rien sur le bus.
// N'importe quel ESP32 (ou ESP32-S3) + un transceiver 3,3 V (SN65HVD230, TJA1051T/3...).
// Prise OBD : broche 6 = CAN-H, broche 14 = CAN-L, broche 4 ou 5 = masse. 250 kbit/s, identifiants 11 bits.
//
// Sortie série (921600 bauds), une ligne par trame dont le contenu a changé :
//     <millisecondes> <identifiant hex> <octets hex>      ex. : 123456 766 04 16 10 FF 00 A4 01 01
// Commandes (terminées par un retour à la ligne) :
//     DUMP   active / coupe l'affichage (actif au démarrage)
//     CLEAR  oublie les dernières valeurs : chaque identifiant se réaffiche une fois
#include <Arduino.h>
#include "driver/twai.h"

static const gpio_num_t CAN_TX = GPIO_NUM_5;   // à adapter à ton câblage
static const gpio_num_t CAN_RX = GPIO_NUM_4;

struct Last { uint32_t id; uint8_t dlc; uint8_t data[8]; };
static Last table[64];
static int count = 0;
static bool dump = true;

static bool changed(const twai_message_t& m) {
    for (int i = 0; i < count; i++) {
        Last& e = table[i];
        if (e.id != m.identifier) continue;
        if (e.dlc == m.data_length_code && !memcmp(e.data, m.data, e.dlc)) return false;
        e.dlc = m.data_length_code;
        memcpy(e.data, m.data, 8);
        return true;
    }
    if (count < 64) {
        Last& e = table[count++];
        e.id = m.identifier;
        e.dlc = m.data_length_code;
        memcpy(e.data, m.data, 8);
    }
    return true;
}

void setup() {
    Serial.begin(921600);
    // TWAI_MODE_LISTEN_ONLY : pas d'émission, pas même d'acquittement
    twai_general_config_t g = TWAI_GENERAL_CONFIG_DEFAULT(CAN_TX, CAN_RX, TWAI_MODE_LISTEN_ONLY);
    g.rx_queue_len = 128;
    g.tx_queue_len = 0;
    twai_timing_config_t t = TWAI_TIMING_CONFIG_250KBITS();
    twai_filter_config_t f = TWAI_FILTER_CONFIG_ACCEPT_ALL();
    bool ok = twai_driver_install(&g, &t, &f) == ESP_OK && twai_start() == ESP_OK;
    Serial.printf("# CAN 250 kbit/s, écoute seule : %s\n", ok ? "ok" : "ÉCHEC");
}

void loop() {
    if (Serial.available()) {
        String cmd = Serial.readStringUntil('\n');
        cmd.trim();
        if (cmd == "DUMP") dump = !dump;
        else if (cmd == "CLEAR") count = 0;
    }
    twai_message_t m;
    while (twai_receive(&m, pdMS_TO_TICKS(5)) == ESP_OK) {
        if (m.extd || m.rtr || m.data_length_code > 8) continue;
        if (!changed(m) || !dump) continue;
        char line[64];
        int n = snprintf(line, sizeof line, "%lu %03lX", (unsigned long)millis(), (unsigned long)m.identifier);
        for (int i = 0; i < m.data_length_code; i++) n += snprintf(line + n, sizeof line - n, " %02X", m.data[i]);
        Serial.println(line);
    }
}
