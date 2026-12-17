// Émulateur PC : juste ce que le firmware utilise d'Arduino et de FreeRTOS.
#pragma once
#include <stdarg.h>
#include <stddef.h>
#include <stdint.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>
#include <time.h>
#include <math.h>
#include <new>
#include <string>

#define IRAM_ATTR
uint32_t millis();
void delay(uint32_t ms);
template <class T, class L, class H> auto constrain(T v, L lo, H hi) -> long { return v < lo ? (long)lo : (v > hi ? (long)hi : (long)v); }

class String : public std::string {
public:
    String() {}
    String(const char* s) : std::string(s ? s : "") {}
    String(const std::string& s) : std::string(s) {}
    String(int v) : std::string(std::to_string(v)) {}
    long toInt() const { return atol(c_str()); }
    int indexOf(char c, int from = 0) const { auto p = find(c, from); return p == npos ? -1 : (int)p; }
    int indexOf(const char* s) const { auto p = find(s); return p == npos ? -1 : (int)p; }
    String substring(int a, int b = -1) const {
        if (a < 0) a = 0;
        if (b < 0 || b > (int)size()) b = size();
        return a >= b ? String() : String(substr(a, b - a));
    }
    bool startsWith(const char* s) const { return rfind(s, 0) == 0; }
    bool endsWith(const char* s) const { size_t n = strlen(s); return size() >= n && compare(size() - n, n, s) == 0; }
    void trim() {
        size_t a = find_first_not_of(" \t\r\n"), b = find_last_not_of(" \t\r\n");
        *this = a == npos ? String() : String(substr(a, b - a + 1));
    }
    void toUpperCase() { for (char& c : *this) c = toupper((unsigned char)c); }
};
inline String operator+(const String& a, const String& b) { return String((const std::string&)a + (const std::string&)b); }
inline String operator+(const char* a, const String& b) { return String(std::string(a) + (const std::string&)b); }
inline String operator+(const String& a, const char* b) { return String((const std::string&)a + b); }

struct SerialPort {
    void begin(long) {}
    void setRxBufferSize(int) {}
    void setTxBufferSize(int) {}
    void flush() {}
    void setRxFIFOFull(int) {}
    int available();
    String readStringUntil(char end);
    void printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    void println(const char* s = "");
    void println(const String& s) { println(s.c_str()); }
};
extern SerialPort Serial;

struct EspInfo {
    uint32_t getFreeHeap() { return 0; }
    void restart() { exit(0); }
    uint32_t getMinFreeHeap() { return 0; }
    uint32_t getFreePsram() { return 0; }
};
extern EspInfo ESP;

// ---- FreeRTOS ----
typedef void* SemaphoreHandle_t;
typedef void* TaskHandle_t;
#define portMAX_DELAY 0xFFFFFFFFu
#define pdTRUE 1
#define pdMS_TO_TICKS(ms) (ms)
SemaphoreHandle_t xSemaphoreCreateMutex();
void xSemaphoreTake(SemaphoreHandle_t, uint32_t);
void xSemaphoreGive(SemaphoreHandle_t);
void xTaskCreatePinnedToCore(void (*fn)(void*), const char*, int, void* arg, int, TaskHandle_t* handle, int);
uint32_t ulTaskNotifyTake(int, uint32_t);
void xTaskNotifyGive(TaskHandle_t);
TaskHandle_t xTaskGetCurrentTaskHandle();
inline void vTaskDelay(uint32_t ms) { delay(ms); }

#include "esp_heap_caps.h"
