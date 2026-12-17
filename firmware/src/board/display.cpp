#include "display.h"
#include "../core/gfx.h"
#include <Arduino.h>
#include <Wire.h>
#include "esp_heap_caps.h"
#include "esp_intr_alloc.h"
#include "esp_lcd_panel_ops.h"
#include "esp_lcd_panel_rgb.h"
#include "esp_private/cache_utils.h"
#include "esp_timer.h"

// ------------------------------------------------------------ expandeur CH32V003
namespace io {
static const uint8_t ADDR = 0x24;
static uint8_t outputs = 0xFF;

static void write(uint8_t reg, uint8_t val) {
    Wire.beginTransmission(ADDR);
    Wire.write(reg);
    Wire.write(val);
    Wire.endTransmission();
}

void begin() {
    Wire.begin(8, 9, 400000);
    delay(20);
    write(0x02, 0xFF);        // tout en sortie
    delay(10);
    write(0x03, outputs);     // alimentation dalle, sortie du reset, DISP
    delay(20);
}

void pin(uint8_t n, bool high) {
    if (high) outputs |= (1 << n);
    else outputs &= ~(1 << n);
    write(0x03, outputs);
}

void backlight(uint8_t percent) {
    if (percent > 100) percent = 100;
    // PWM inversé sur cette carte : 0 = pleine luminosité, 240 = minimum
    int v = (int)((100 - percent) * 2.3f);
    write(0x05, v > 240 ? 240 : v);
}
}  // namespace io

// ------------------------------------------------------------ dalle RGB
// Pendant esp_lcd_new_rgb_panel on retire ESP_INTR_FLAG_IRAM : les interruptions LCD sont
// ainsi masquées pendant les écritures Flash (appairage BLE, réglages) au lieu de planter.
static volatile bool stripIram = false;

// Priorité 3 (la plus haute pour du code C) au lieu de 1 : avec le Wi-Fi, les autres interruptions
// retardaient la recopie de l'image, qui sautait.
static int lcdFlags(int flags) {
    flags &= ~(ESP_INTR_FLAG_IRAM | ESP_INTR_FLAG_LEVELMASK);
    return flags | ESP_INTR_FLAG_LEVEL3;
}

extern "C" {
esp_err_t __real_esp_intr_alloc_intrstatus(int, int, uint32_t, uint32_t, intr_handler_t, void*, intr_handle_t*);
esp_err_t __wrap_esp_intr_alloc_intrstatus(int source, int flags, uint32_t reg, uint32_t mask, intr_handler_t h, void* arg,
                                           intr_handle_t* out) {
    if (stripIram) flags = lcdFlags(flags);
    return __real_esp_intr_alloc_intrstatus(source, flags, reg, mask, h, arg, out);
}
esp_err_t __wrap_esp_intr_alloc(int source, int flags, intr_handler_t h, void* arg, intr_handle_t* out) {
    if (stripIram) flags = lcdFlags(flags);
    return __real_esp_intr_alloc_intrstatus(source, flags, 0, 0, h, arg, out);
}
}

namespace display {

static const int W = 1024, H = 600;
// 20 lignes = 1,3 ms par morceau (10 puis 15 débordaient avec le Wi-Fi). 600 doit en être un multiple.
static const int BOUNCE_LINES = 20;
static const uint32_t CHUNK_US_21 = BOUNCE_LINES * 66;          // à 21 MHz
static volatile uint32_t CHUNK_US = CHUNK_US_21;                    // à l'horloge actuelle
static uint16_t* fb[2] = {nullptr, nullptr};
static volatile uint8_t front = 0, wanted = 0;

// Chaque morceau doit être copié avant que le précédent soit affiché, sinon l'image saute.
static volatile uint32_t frameStart = 0;
static volatile bool needResync = false;
static volatile uint32_t lateAt[8] = {0};
static volatile uint8_t lateIdx = 0;
static volatile uint32_t lateCount = 0, lastCall = 0, worstGap = 0, worstCopy = 0, slowCount = 0, copySum = 0, copyN = 0;

static volatile uint8_t copying = 0;
static volatile uint32_t slowAt[48] = {0};
static volatile uint32_t slowIdx = 0;

static bool IRAM_ATTR onBounce(esp_lcd_panel_handle_t, void* bounce, int posPx, int bytes, void*) {
    if (!spi_flash_cache_enabled() || !fb[0]) return false;
    uint32_t t0 = (uint32_t)esp_timer_get_time();
    uint32_t gap = lastCall ? t0 - lastCall : 0;
    if (gap < CHUNK_US + 3000) {              // au-delà : pause verticale entre deux trames
        if (gap > worstGap) worstGap = gap;
        if (gap > CHUNK_US * 3 / 2) {
            lateCount = lateCount + 1;
            needResync = true;
            uint32_t ms = t0 / 1000;
            if (ms - lateAt[(lateIdx + 7) & 7] > 500) {   // un raté par demi-seconde suffit
                lateAt[lateIdx & 7] = ms;
                lateIdx = lateIdx + 1;
            }
        }
    }
    lastCall = t0;
    if (posPx == 0) {
        front = wanted;
        frameStart = t0;
    }           // échange en début de trame : pas de déchirure
    copying = 1;
    memcpy(bounce, fb[front] + posPx, bytes);
    copying = 0;
    uint32_t took = (uint32_t)esp_timer_get_time() - t0;
    if (took > worstCopy) worstCopy = took;
    if (took > CHUNK_US * 9 / 10) {
        slowCount = slowCount + 1;
        needResync = true;    // copie en retard : le balayage peut rester décalé, on le recale au prochain retour vertical
        uint32_t ms = t0 / 1000;
        if (ms - slowAt[(slowIdx + 47) % 48] > 100) {   // une par dixième de seconde suffit
            slowAt[slowIdx % 48] = ms;
            slowIdx = slowIdx + 1;
        }
    }
    copySum = copySum + took;
    copyN = copyN + 1;
    return false;
}

void health(uint32_t& late, uint32_t& gapUs, uint32_t& copyUs, uint32_t& slow, uint32_t& avgUs) {
    late = lateCount; gapUs = worstGap; copyUs = worstCopy; slow = slowCount;
    avgUs = copyN ? copySum / copyN : 0;
    lateCount = worstGap = worstCopy = slowCount = copySum = copyN = 0;
}

int slowTimes(uint32_t* out, int n) {
    uint32_t c = slowIdx;
    int k = 0;
    for (uint32_t i = c > 48 ? c - 48 : 0; i < c && k < n; i++) out[k++] = slowAt[i % 48];
    return k;
}

int lastGlitches(uint32_t* out, int n) {
    int k = 0;
    for (int i = 1; i <= 8 && k < n; i++) {
        uint32_t t = lateAt[(lateIdx - i) & 7];
        if (t) out[k++] = t;
    }
    return k;
}

// Le premier morceau de la trame suivante vient d'être préparé : restent la fin de la trame
// et le retour vertical (environ 5 ms) pendant lesquels une courte écriture en Flash ne se voit pas.
void waitBlank() {
    uint32_t start = millis();
    uint32_t seen = frameStart;
    while (millis() - start < 150) {
        uint32_t f = frameStart;
        if (f != seen && (uint32_t)esp_timer_get_time() - f < 400) return;
        if (f != seen) seen = f;
        taskYIELD();
    }
}

static esp_lcd_panel_handle_t panel = nullptr;

// Après un raté (morceau recopié trop tard, interruptions masquées pendant une écriture en Flash),
// le balayage peut rester décalé de quelques lignes : on relance le DMA au prochain retour vertical.
void resyncIfNeeded() {
    if (!needResync || !panel) return;
    needResync = false;
    esp_lcd_rgb_panel_restart(panel);
}

void resyncAfterFlash() { needResync = true; }

// Pour les essais devant l'écran (non mémorisé) : prend effet à la trame suivante
bool setPixelClock(uint32_t hz) {
    if (!panel || esp_lcd_rgb_panel_set_pclk(panel, hz) != ESP_OK) return false;
    CHUNK_US = (uint32_t)((uint64_t)CHUNK_US_21 * 21000000u / hz);
    return true;
}

bool begin() {
    for (int i = 0; i < 2; i++) {
        fb[i] = (uint16_t*)heap_caps_aligned_alloc(64, W * H * 2, MALLOC_CAP_SPIRAM | MALLOC_CAP_8BIT);
        if (!fb[i]) return false;
        memset(fb[i], 0, W * H * 2);
    }
    esp_lcd_rgb_panel_config_t cfg = {};
    cfg.clk_src = LCD_CLK_SRC_DEFAULT;
    cfg.timings.pclk_hz = 21 * 1000 * 1000;   // stable avec le Wi-Fi actif
    cfg.timings.h_res = W;
    cfg.timings.v_res = H;
    cfg.timings.hsync_pulse_width = 162;
    cfg.timings.hsync_back_porch = 152;
    cfg.timings.hsync_front_porch = 48;
    cfg.timings.vsync_pulse_width = 45;
    cfg.timings.vsync_back_porch = 13;
    cfg.timings.vsync_front_porch = 3;
    cfg.timings.flags.pclk_active_neg = 1;
    cfg.data_width = 16;
    cfg.bits_per_pixel = 16;
    cfg.num_fbs = 0;
    cfg.bounce_buffer_size_px = W * BOUNCE_LINES;
    cfg.sram_trans_align = 4;
    cfg.psram_trans_align = 64;
    cfg.hsync_gpio_num = 46;
    cfg.vsync_gpio_num = 3;
    cfg.de_gpio_num = 5;
    cfg.pclk_gpio_num = 7;
    cfg.disp_gpio_num = -1;
    const int pins[16] = {14, 38, 18, 17, 10, 39, 0, 45, 48, 47, 21, 1, 2, 42, 41, 40};
    for (int i = 0; i < 16; i++) cfg.data_gpio_nums[i] = pins[i];
    cfg.flags.no_fb = 1;

    stripIram = true;
    busBusy = &copying;
    esp_err_t err = esp_lcd_new_rgb_panel(&cfg, &panel);
    if (err == ESP_OK) {
        esp_lcd_rgb_panel_event_callbacks_t cbs = {};
        cbs.on_bounce_empty = onBounce;
        err = esp_lcd_rgb_panel_register_event_callbacks(panel, &cbs, nullptr);
    }
    if (err == ESP_OK) err = esp_lcd_panel_init(panel);
    stripIram = false;
    return err == ESP_OK;
}

uint16_t* buffer(int i) { return fb[i]; }
int backIndex() { return wanted ^ 1; }

void present() {
    wanted = wanted ^ 1;
    // attendre que le balayage ait basculé avant de redessiner l'ancien tampon
    uint32_t t0 = millis();
    while (front != wanted && millis() - t0 < 120) delay(1);
}

}  // namespace display
