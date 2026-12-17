// Bus CAN simulé. Comme sur la carte : réception seule, aucune fonction d'émission.
#pragma once
#include <stdint.h>
typedef int esp_err_t;
#define ESP_OK 0
#define GPIO_NUM_19 19
#define GPIO_NUM_20 20
#define TWAI_MODE_LISTEN_ONLY 2
struct twai_general_config_t { int tx, rx, mode; uint32_t rx_queue_len, tx_queue_len; };
struct twai_timing_config_t { int kbps; };
struct twai_filter_config_t { int all; };
#define TWAI_GENERAL_CONFIG_DEFAULT(t, r, m) {t, r, m, 5, 5}
#define TWAI_TIMING_CONFIG_125KBITS() {125}
#define TWAI_TIMING_CONFIG_250KBITS() {250}
#define TWAI_TIMING_CONFIG_500KBITS() {500}
#define TWAI_FILTER_CONFIG_ACCEPT_ALL() {1}
struct twai_message_t { uint32_t identifier; uint8_t data_length_code; uint8_t data[8]; bool extd, rtr; };
enum twai_state_t { TWAI_STATE_STOPPED, TWAI_STATE_RUNNING, TWAI_STATE_BUS_OFF, TWAI_STATE_RECOVERING };
struct twai_status_info_t { twai_state_t state; uint32_t bus_error_count; };
inline esp_err_t twai_driver_install(const twai_general_config_t*, const twai_timing_config_t*, const twai_filter_config_t*) { return ESP_OK; }
inline esp_err_t twai_driver_uninstall() { return ESP_OK; }
inline esp_err_t twai_start() { return ESP_OK; }
inline esp_err_t twai_stop() { return ESP_OK; }
inline esp_err_t twai_initiate_recovery() { return ESP_OK; }
inline esp_err_t twai_get_status_info(twai_status_info_t* s) { s->state = TWAI_STATE_RUNNING; s->bus_error_count = 0; return ESP_OK; }
inline const char* esp_err_to_name(esp_err_t) { return "ESP_OK"; }
esp_err_t twai_receive(twai_message_t* m, uint32_t waitMs);
