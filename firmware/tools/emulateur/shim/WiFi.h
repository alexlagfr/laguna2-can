#pragma once
#include <Arduino.h>
struct IPAddress { uint8_t a, b, c, d; IPAddress(int a = 0, int b = 0, int c = 0, int d = 0) : a(a), b(b), c(c), d(d) {} };
#define WIFI_AP 1
#define WIFI_OFF 0
#define WIFI_POWER_15dBm 60
struct WiFiClass {
    void persistent(bool) {}
    void mode(int) {}
    void softAP(const char*, const char*, int) {}
    IPAddress softAPIP() { return IPAddress(127, 0, 0, 1); }
    int softAPgetStationNum() { return 0; }
    void setTxPower(int) {}
    void softAPdisconnect(bool) {}
};
extern WiFiClass WiFi;
// connexion locale (commande série « HTTP ... ») : le port 80 de la carte est redirigé vers l'émulateur
struct WiFiClient {
    int fd = -1;
    bool connect(IPAddress, int port, int timeoutMs);
    void printf(const char* fmt, ...) __attribute__((format(printf, 2, 3)));
    bool connected();
    int available();
    int read(uint8_t* buf, int n);
    void stop();
};
