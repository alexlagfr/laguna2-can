// Émulateur PC du firmware : matériel simulé + page de commande. Lancer : tools/emulateur/lancer.sh
#include <Arduino.h>
#include <Preferences.h>
#include <WebServer.h>
#include <WiFi.h>
#include <driver/twai.h>
#include "../../src/board/app.h"
#include "../../src/board/display.h"
#include "../../src/core/ui.h"
#include "emu.h"

#include <arpa/inet.h>
#include <dirent.h>
#include <netinet/in.h>
#include <poll.h>
#include <signal.h>
#include <sys/socket.h>
#include <unistd.h>
#include <algorithm>
#include <atomic>
#include <chrono>
#include <condition_variable>
#include <deque>
#include <mutex>
#include <thread>
#include <vector>

void setup();
void loop();

static int PORT_EMU = 8770, PORT_WEB = 8771;      // EMU_PORT=n déplace les deux (n et n+1)
static std::string ROOT = ".";

// ================================================================ Arduino / FreeRTOS
using Clock = std::chrono::steady_clock;
static const Clock::time_point T0 = Clock::now();
uint32_t millis() { return (uint32_t)std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now() - T0).count() + 1; }
void delay(uint32_t ms) { std::this_thread::sleep_for(std::chrono::milliseconds(ms)); }
static uint64_t micros64() { return std::chrono::duration_cast<std::chrono::microseconds>(Clock::now() - T0).count(); }

SerialPort Serial;
EspInfo ESP;
WiFiClass WiFi;

static std::mutex serialMux;
static std::deque<std::string> serialIn, serialOut;
static void serialLine(const std::string& l) {
    std::lock_guard<std::mutex> g(serialMux);
    serialOut.push_back(l);
    while (serialOut.size() > 200) serialOut.pop_front();
    fprintf(stdout, "%s\n", l.c_str());
    fflush(stdout);
}
int SerialPort::available() { std::lock_guard<std::mutex> g(serialMux); return serialIn.size(); }
String SerialPort::readStringUntil(char) {
    std::lock_guard<std::mutex> g(serialMux);
    if (serialIn.empty()) return String();
    String s(serialIn.front());
    serialIn.pop_front();
    return s;
}
void SerialPort::printf(const char* fmt, ...) {
    char b[2048];
    va_list a;
    va_start(a, fmt);
    vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    std::string s = b;
    while (!s.empty() && (s.back() == '\n' || s.back() == '\r')) s.pop_back();
    serialLine(s);
}
void SerialPort::println(const char* s) { serialLine(s); }

SemaphoreHandle_t xSemaphoreCreateMutex() { return new std::mutex; }
void xSemaphoreTake(SemaphoreHandle_t m, uint32_t) { ((std::mutex*)m)->lock(); }
void xSemaphoreGive(SemaphoreHandle_t m) { ((std::mutex*)m)->unlock(); }

struct Task { std::mutex m; std::condition_variable cv; uint32_t count = 0; };
static thread_local Task* current = nullptr;
TaskHandle_t xTaskGetCurrentTaskHandle() { if (!current) current = new Task; return current; }
void xTaskCreatePinnedToCore(void (*fn)(void*), const char*, int, void* arg, int, TaskHandle_t* handle, int) {
    Task* t = new Task;
    if (handle) *handle = t;
    std::thread([=] { current = t; fn(arg); }).detach();
}
uint32_t ulTaskNotifyTake(int, uint32_t) {
    Task* t = (Task*)xTaskGetCurrentTaskHandle();
    std::unique_lock<std::mutex> g(t->m);
    t->cv.wait(g, [&] { return t->count > 0; });
    uint32_t n = t->count;
    t->count = 0;
    return n;
}
void xTaskNotifyGive(TaskHandle_t h) {
    Task* t = (Task*)h;
    { std::lock_guard<std::mutex> g(t->m); t->count++; }
    t->cv.notify_one();
}

// ================================================================ réglages (fichier)
static std::string prefsFile(const std::string& ns, const char* key) { return ROOT + "/.build/emu_" + ns + "_" + key + ".bin"; }
bool Preferences::begin(const char* ns, bool) { path = ns; return true; }
size_t Preferences::putBytes(const char* key, const void* d, size_t n) {
    FILE* f = fopen(prefsFile(path, key).c_str(), "wb");
    if (!f) return 0;
    n = fwrite(d, 1, n, f);
    fclose(f);
    return n;
}
size_t Preferences::getBytes(const char* key, void* d, size_t n) {
    FILE* f = fopen(prefsFile(path, key).c_str(), "rb");
    if (!f) return 0;
    n = fread(d, 1, n, f);
    fclose(f);
    return n;
}
size_t Preferences::getBytesLength(const char* key) {
    FILE* f = fopen(prefsFile(path, key).c_str(), "rb");
    if (!f) return 0;
    fseek(f, 0, SEEK_END);
    long n = ftell(f);
    fclose(f);
    return n;
}

// ================================================================ écran
static uint16_t* fb[2];
static std::atomic<int> front{0};
static std::atomic<uint32_t> imageNo{1};
static std::atomic<int> light{100};
static std::mutex screenMux;
namespace io {
void begin() {}
void pin(uint8_t, bool) {}
void backlight(uint8_t p) { light = p; }
}
namespace display {
bool begin() { for (auto& b : fb) b = (uint16_t*)calloc(SCREEN_W * SCREEN_H, 2); return true; }
uint16_t* buffer(int i) { return fb[i]; }
int backIndex() { return front ^ 1; }
bool setPixelClock(uint32_t) { return true; }
void health(uint32_t& a, uint32_t& b, uint32_t& c, uint32_t& d, uint32_t& e) { a = b = c = d = e = 0; }
void waitBlank() {}
int slowTimes(uint32_t*, int) { return 0; }
int lastGlitches(uint32_t*, int) { return 0; }
void resyncIfNeeded() {}
void resyncAfterFlash() {}
void present() {
    std::lock_guard<std::mutex> g(screenMux);
    front = front ^ 1;
    imageNo++;
}
}

// ---- vitesse : le PC va bien plus vite que la carte, on attend la différence ----
static std::atomic<int> slow3d{0};          // 0 = vitesse du PC, sinon facteur en dixièmes
static std::atomic<int> statLast{0}, statMax{0}, statImages{0}, statPc{0}, statPcMax{0};
static uint64_t frameStart;
namespace emu {
void debutImage() { frameStart = micros64(); }
void finImage(bool changed) {
    uint64_t pc = micros64() - frameStart;
    uint64_t board = slow3d ? pc * slow3d / 10 : pc;
    if (board > pc) std::this_thread::sleep_for(std::chrono::microseconds(board - pc));
    if (changed) {
        statLast = board / 1000;
        statPc = pc;
        if ((int)pc > statPcMax) statPcMax = pc;
        if ((int)(board / 1000) > statMax) statMax = board / 1000;
        statImages++;
    }
}
}

// ================================================================ iPhone simulé
static std::mutex mediaMux;
static bool phone = false, playing = true, clockSet = false;
static std::string title = "Titre de démonstration", artist = "Artiste";
static float elapsed = 30;
static uint32_t elapsedAt = 0;
namespace ble {
void begin() {}
void read(Media& m) {
    std::lock_guard<std::mutex> g(mediaMux);
    m = Media();
    m.connected = phone;
    m.clockValid = phone || clockSet;
    if (m.clockValid) {
        time_t now = time(nullptr);
        struct tm t;
        localtime_r(&now, &t);
        m.hour = t.tm_hour; m.minute = t.tm_min; m.second = t.tm_sec;
        m.day = t.tm_mday; m.month = t.tm_mon + 1; m.weekday = t.tm_wday;
    }
    if (!phone) return;
    uint32_t now = millis();
    if (playing && elapsedAt) elapsed += (now - elapsedAt) / 1000.0f;
    elapsedAt = now;
    if (elapsed > 215) elapsed = 0;
    m.playing = playing;
    snprintf(m.title, sizeof m.title, "%s", title.c_str());
    snprintf(m.artist, sizeof m.artist, "%s", artist.c_str());
    snprintf(m.app, sizeof m.app, "Musique");
    m.duration = 215;
    m.elapsed = elapsed;
}
void setClock(int, int, int, int, int, int) { clockSet = true; }
bool command(uint8_t c) {
    std::lock_guard<std::mutex> g(mediaMux);
    if (!phone) return false;
    if (c <= 2) playing = c == 2 ? !playing : c == 0;
    else elapsed = 0;
    return true;
}
}

// ================================================================ voiture simulée : des trames CAN
static std::mutex carMux;
static std::map<std::string, float> car = {{"contact", 1}, {"rpm", 850}, {"speed", 0}, {"coolant", 85}, {"flasher", 700}};
static std::mutex canMux;
static std::condition_variable canCv;
static std::deque<twai_message_t> canQueue;

static void push(uint32_t id, std::initializer_list<int> bytes) {
    twai_message_t m = {};
    m.identifier = id;
    for (int b : bytes) m.data[m.data_length_code++] = b;
    std::lock_guard<std::mutex> g(canMux);
    if (canQueue.size() < 128) canQueue.push_back(m);
    canCv.notify_one();
}
esp_err_t twai_receive(twai_message_t* m, uint32_t wait) {
    std::unique_lock<std::mutex> g(canMux);
    if (!canCv.wait_for(g, std::chrono::milliseconds(wait), [] { return !canQueue.empty(); })) return -1;
    *m = canQueue.front();
    canQueue.pop_front();
    return ESP_OK;
}

static std::mutex replayMux;
static std::string replayName;

static void generator() {
    for (;;) {
        delay(20);
        { std::lock_guard<std::mutex> g(replayMux); if (!replayName.empty()) continue; }
        std::map<std::string, float> c;
        { std::lock_guard<std::mutex> g(carMux); c = car; }
        auto on = [&](const char* k) { return c[k] != 0; };
        if (!on("contact")) continue;                   // plus de trames : le firmware voit le CAN muet
        int rpm = (int)c["rpm"] * 8, speed = (int)(c["speed"] * 100);
        push(0x0FA, {rpm >> 8, rpm & 255, 0, (int)(c["throttle"] * 255 / 100), on("brake") ? 0x40 : 0, 0, 0, 0});
        int speed731 = (int)(c["speed"] * 104);
        push(0x731, {0, 0x94, 0xFF, 0xFE, on("belt") ? 0x0C : 0x0D, speed731 >> 8, speed731 & 255});
        static uint8_t fuel = 0;
        static uint32_t fuelMs = 0;
        float lph = 0.8f + c["rpm"] / 1000.0f * (0.3f + c["throttle"] / 30.0f);   // débit approximatif
        if (millis() - fuelMs >= 100) { fuel += (uint8_t)(lph / 3600.0f * 0.1f / 80e-6f + 0.5f); fuelMs = millis(); }
        static const int CRUISE[] = {0x00, 0x10, 0x12, 0x02, 0x08, 0x06, 0x02};
        int cr = (int)c["cruise"] % 7, target = cr && c["cruiseSpd"] >= 30 ? (int)c["cruiseSpd"] : 0xFE;
        push(0x77A, {(int)c["coolant"] + 40, fuel, 0, 0, CRUISE[cr], 0, 0, target});
        push(0x741, {speed >> 8, speed & 255, 0, 0, 0, 0});
        float steer = c["steer"];
        int raw = (int)(fabsf(steer) * 10) | (steer >= 0 ? 0x8000 : 0);
        push(0x201, {0, 0, 0, 0, raw >> 8, raw & 255, 0, 0});
        int d0 = (on("doorFL") ? 0x08 : 0) | (on("doorFR") ? 0x10 : 0) | (on("doorRL") ? 0x20 : 0) |
                 (on("doorRR") ? 0x40 : 0) | (on("trunk") ? 0x80 : 0) | (on("pos") ? 0x04 : 0);
        bool neutral = on("neutral") || (c["speed"] < 1 && !on("reverse"));
        int d5 = (on("low") ? 0x80 : 0) | (on("high") ? 0x40 : 0) | (on("reverse") ? 0 : (neutral ? 0x04 : 0x05));
        // le clignotant de la voiture bat réellement (flasher = période en ms, 0 = signal continu)
        uint32_t period = (uint32_t)c["flasher"];
        bool beat = !period || millis() % period < period / 2;
        int d7 = ((on("turnL") || on("hazard")) && beat ? 0x10 : 0) | ((on("turnR") || on("hazard")) && beat ? 0x20 : 0);
        push(0x766, {d0, 0, on("locked") ? 0x10 : 0, 0, 0, d5, 0, d7});
        push(0x5EC, {0, 0, 0, 0, on("fogF") ? 0x02 : 0});
        push(0x386, {0, 0, 0, 0, 0, on("reverse") ? 0x02 : 0});
        int slosh = c["speed"] > 5 ? (int)(rand() % 5) - 2 : 0;             // le carburant ballotte en roulant
        push(0x711, {on("handbrake") ? 0x04 : 0, 0x03, 0x6F, 0x9F, 0, on("fogR") ? 0x08 : 0, 0, std::max(0, std::min(127, (int)c["fuel"] + slosh))});
    }
}

// ---- rejeu d'un journal : « [hh:mm:ss.mmm] [0x766] DLC:8 DATA: .. » ou « ms ID octets » (boîte noire) ----
static void replay(std::string name) {
    FILE* f = fopen((ROOT + "/test/" + name).c_str(), "r");
    char line[256];
    double previous = -1;
    while (f && fgets(line, sizeof line, f)) {
        { std::lock_guard<std::mutex> g(replayMux); if (replayName != name) break; }
        unsigned id, dlc, h, m, b[8];
        double t, s;
        int used = 0, n = 0;
        const char* data = nullptr;
        if (sscanf(line, "[%u:%u:%lf] [0x%X] DLC:%u DATA:%n", &h, &m, &s, &id, &dlc, &used) >= 5 && used) {
            t = h * 3600000.0 + m * 60000.0 + s * 1000;
            data = line + used;
        } else if (sscanf(line, "%lf %X%n", &t, &id, &used) == 2) {
            data = line + used;
            dlc = 8;
        } else continue;
        for (int k; n < (int)dlc && n < 8 && sscanf(data, " %x%n", &b[n], &k) == 1; n++) data += k;
        if (previous >= 0 && t > previous) delay((uint32_t)std::min(t - previous, 500.0));
        previous = t;
        twai_message_t msg = {};
        msg.identifier = id;
        msg.data_length_code = n;
        for (int i = 0; i < n; i++) msg.data[i] = b[i];
        std::lock_guard<std::mutex> g(canMux);
        if (canQueue.size() < 128) canQueue.push_back(msg);
        canCv.notify_one();
    }
    if (f) fclose(f);
    std::lock_guard<std::mutex> g(replayMux);
    if (replayName == name) replayName.clear();
}

// ================================================================ HTTP
static int listenLocal(int port) {
    int s = socket(AF_INET, SOCK_STREAM, 0), yes = 1;
    setsockopt(s, SOL_SOCKET, SO_REUSEADDR, &yes, sizeof yes);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(port);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);          // PC seulement
    if (bind(s, (sockaddr*)&a, sizeof a) || listen(s, 16)) {
        fprintf(stderr, "Port %d déjà pris : l'émulateur tourne peut-être déjà.\n", port);
        exit(1);
    }
    return s;
}
static void sendAll(int fd, const void* d, size_t n) {
    const char* p = (const char*)d;
    while (n) {
        ssize_t k = send(fd, p, n, MSG_NOSIGNAL);
        if (k <= 0) return;
        p += k;
        n -= k;
    }
}
static std::string decodeUrl(const std::string& s) {
    std::string o;
    for (size_t i = 0; i < s.size(); i++) {
        if (s[i] == '%' && i + 2 < s.size()) { o += (char)strtol(s.substr(i + 1, 2).c_str(), nullptr, 16); i += 2; }
        else o += s[i] == '+' ? ' ' : s[i];
    }
    return o;
}
struct Request { std::string method, path, body; std::map<std::string, std::string> q; };
static bool readRequest(int fd, int port, Request& r) {
    std::string in;
    char buf[4096];
    size_t head;
    while ((head = in.find("\r\n\r\n")) == std::string::npos) {
        pollfd p = {fd, POLLIN, 0};
        if (poll(&p, 1, 2000) <= 0) return false;
        ssize_t n = recv(fd, buf, sizeof buf, 0);
        if (n <= 0 || in.size() > 65536) return false;
        in.append(buf, n);
    }
    std::string h = in.substr(0, head), low = h;
    for (char& c : low) c = tolower((unsigned char)c);
    // refuse les requêtes qu'un site web enverrait vers le PC sous un autre nom
    std::string p = std::to_string(port);
    if (low.find("host: 127.0.0.1:" + p) == std::string::npos && low.find("host: localhost:" + p) == std::string::npos &&
        low.find("host: carte\r") == std::string::npos) return false;
    size_t len = 0, at = low.find("content-length:");
    if (at != std::string::npos) len = std::min(atol(low.c_str() + at + 15), 65536L);
    r.body = in.substr(head + 4);
    while (r.body.size() < len) {
        ssize_t n = recv(fd, buf, sizeof buf, 0);
        if (n <= 0) return false;
        r.body.append(buf, n);
    }
    size_t a = h.find(' '), b = h.find(' ', a + 1);
    if (a == std::string::npos || b == std::string::npos) return false;
    r.method = h.substr(0, a);
    std::string url = h.substr(a + 1, b - a - 1), query;
    size_t m = url.find('?');
    r.path = url.substr(0, m);
    if (m != std::string::npos) query = url.substr(m + 1);
    for (size_t i = 0; i < query.size();) {
        size_t e = query.find('&', i);
        if (e == std::string::npos) e = query.size();
        std::string kv = query.substr(i, e - i);
        size_t q = kv.find('=');
        r.q[decodeUrl(kv.substr(0, q))] = q == std::string::npos ? "" : decodeUrl(kv.substr(q + 1));
        i = e + 1;
    }
    return true;
}
static void reply(int fd, const char* type, const void* d, size_t n, int code = 200) {
    char h[256];
    int k = snprintf(h, sizeof h, "HTTP/1.1 %d OK\r\nContent-Type: %s\r\nContent-Length: %zu\r\nCache-Control: no-store\r\nConnection: close\r\n\r\n", code, type, n);
    sendAll(fd, h, k);
    sendAll(fd, d, n);
}

// ---- le WebServer du firmware (page du téléphone) ----
void WebServer::begin() { listener = listenLocal(PORT_WEB); }
void WebServer::handleClient() {
    pollfd p = {listener, POLLIN, 0};
    if (poll(&p, 1, 0) <= 0) return;
    client = accept(listener, nullptr, nullptr);
    if (client < 0) return;
    Request r;
    if (readRequest(client, PORT_WEB, r)) {
        args.clear();
        for (auto& kv : r.q) args[kv.first] = String(kv.second);
        if (!r.body.empty()) args["plain"] = String(r.body);
        extra.clear();
        lengthSet = false;
        HTTPMethod m = r.method == "POST" ? HTTP_POST : (r.method == "DELETE" ? HTTP_DELETE : HTTP_GET);
        Fn fn = fallback;
        for (auto& route : routes)
            if (route.path == r.path && (route.m == HTTP_ANY || route.m == m)) { fn = route.fn; break; }
        if (fn) fn();
    }
    close(client);
    client = -1;
}
void WebServer::send(int code, const char* type, const char* body) {
    size_t n = strlen(body);
    std::string h = "HTTP/1.1 " + std::to_string(code) + " OK\r\nContent-Type: " + type + "\r\nConnection: close\r\n" + extra;
    size_t len = lengthSet ? length : n;
    if (len != CONTENT_LENGTH_UNKNOWN) h += "Content-Length: " + std::to_string(len) + "\r\n";
    h += "\r\n";
    sendAll(client, h.data(), h.size());
    sendAll(client, body, n);
}
void WebServer::sendContent(const char* d, size_t n) { sendAll(client, d, n); }

bool WiFiClient::connect(IPAddress, int, int) {
    fd = socket(AF_INET, SOCK_STREAM, 0);
    sockaddr_in a = {};
    a.sin_family = AF_INET;
    a.sin_port = htons(PORT_WEB);
    a.sin_addr.s_addr = htonl(INADDR_LOOPBACK);
    return ::connect(fd, (sockaddr*)&a, sizeof a) == 0;
}
void WiFiClient::printf(const char* fmt, ...) {
    char b[4096];
    va_list a;
    va_start(a, fmt);
    int n = vsnprintf(b, sizeof b, fmt, a);
    va_end(a);
    sendAll(fd, b, std::min(n, (int)sizeof b - 1));
}
int WiFiClient::available() {
    pollfd p = {fd, POLLIN, 0};
    if (fd < 0 || poll(&p, 1, 0) <= 0) return 0;
    char c;
    return recv(fd, &c, 1, MSG_PEEK) > 0 ? 1 : (stop(), 0);
}
bool WiFiClient::connected() { return fd >= 0; }
int WiFiClient::read(uint8_t* buf, int n) { return recv(fd, buf, n, 0); }
void WiFiClient::stop() { if (fd >= 0) close(fd); fd = -1; }

// ---- la page de l'émulateur ----
static std::string readFile(const std::string& p) {
    std::string s;
    if (FILE* f = fopen(p.c_str(), "rb")) {
        char b[4096];
        for (size_t n; (n = fread(b, 1, sizeof b, f)) > 0;) s.append(b, n);
        fclose(f);
    }
    return s;
}
static std::string jsonText(const std::string& s) {
    std::string o = "\"";
    for (unsigned char c : s) {
        if (c == '"' || c == '\\') o += '\\';
        if (c >= 32) o += c;
    }
    return o + "\"";
}
static std::vector<std::string> logs() {
    std::vector<std::string> v;
    if (DIR* d = opendir((ROOT + "/test").c_str())) {
        while (dirent* e = readdir(d)) {
            std::string n = e->d_name;
            if (n.size() > 4 && n.substr(n.size() - 4) == ".log") v.push_back(n);
        }
        closedir(d);
    }
    return v;
}

static void serve(int fd) {
    Request r;
    if (!readRequest(fd, PORT_EMU, r)) { close(fd); return; }
    if (r.path == "/") {
        std::string p = readFile(ROOT + "/tools/emulateur/page.html");
        reply(fd, "text/html; charset=utf-8", p.data(), p.size());
    } else if (r.path == "/ecran") {
        uint32_t have = strtoul(r.q["n"].c_str(), nullptr, 10);
        for (int i = 0; i < 100 && imageNo == have; i++) delay(5);
        if (imageNo == have) reply(fd, "text/plain", "", 0, 204);
        else {
            std::vector<uint8_t> out(4 + SCREEN_W * SCREEN_H * 2);
            {
                std::lock_guard<std::mutex> g(screenMux);
                uint32_t n = imageNo;
                memcpy(out.data(), &n, 4);
                memcpy(out.data() + 4, fb[front], out.size() - 4);
            }
            reply(fd, "application/octet-stream", out.data(), out.size());
        }
    } else if (r.path == "/voiture" && r.method == "POST") {
        std::lock_guard<std::mutex> g(carMux);
        for (auto& kv : r.q) car[kv.first] = atof(kv.second.c_str());
        reply(fd, "text/plain", "ok", 2);
    } else if (r.path == "/action" && r.method == "POST") {
        if (r.q.count("bouton")) app.buttonPressed = true;
        if (r.q.count("page")) app.pageRequest = atoi(r.q["page"].c_str());
        if (r.q.count("voix")) { push(0x7B1, {0, 0x80}); push(0x7B1, {0, 0}); }     // bouton volant
        if (r.q.count("vitesse")) slow3d = std::max(0, std::min(2000, atoi(r.q["vitesse"].c_str())));
        if (r.q.count("iphone")) { std::lock_guard<std::mutex> g(mediaMux); phone = r.q["iphone"] == "1"; elapsedAt = 0; }
        if (r.q.count("serie")) { std::lock_guard<std::mutex> g(serialMux); serialIn.push_back(r.q["serie"]); }
        if (r.q.count("rejeu")) {
            std::string name = r.q["rejeu"];
            auto all = logs();
            bool known = std::find(all.begin(), all.end(), name) != all.end();
            { std::lock_guard<std::mutex> g(replayMux); replayName = known ? name : ""; }
            if (known) std::thread(replay, name).detach();
        }
        reply(fd, "text/plain", "ok", 2);
    } else if (r.path == "/etat") {
        std::string o = "{\"ms\":" + std::to_string((int)statLast) + ",\"max\":" + std::to_string((int)statMax) +
                        ",\"images\":" + std::to_string((int)statImages) + ",\"lum\":" + std::to_string((int)light) +
                        ",\"pcus\":" + std::to_string((int)statPc) + ",\"pcmax\":" + std::to_string((int)statPcMax) + ",\"facteur\":" + std::to_string((int)slow3d) + ",\"rejeu\":";
        statMax = 0;
        statPcMax = 0;
        { std::lock_guard<std::mutex> g(replayMux); o += jsonText(replayName); }
        o += ",\"logs\":[";
        auto all = logs();
        for (size_t i = 0; i < all.size(); i++) o += (i ? "," : "") + jsonText(all[i]);
        o += "],\"serie\":[";
        {
            std::lock_guard<std::mutex> g(serialMux);
            size_t from = serialOut.size() > 12 ? serialOut.size() - 12 : 0;
            for (size_t i = from; i < serialOut.size(); i++) o += (i > from ? "," : "") + jsonText(serialOut[i].substr(0, 300));
        }
        o += "]}";
        reply(fd, "application/json", o.data(), o.size());
    } else reply(fd, "text/plain", "?", 1, 404);
    close(fd);
}

// ================================================================
char INDEX_PAGE[262144] asm("_binary_web_index_html_start");      // embarquée dans la flash sur la carte

int main(int argc, char** argv) {
    signal(SIGPIPE, SIG_IGN);
    if (const char* p = getenv("EMU_PORT")) { PORT_EMU = atoi(p); PORT_WEB = PORT_EMU + 1; }
    if (argc > 1) ROOT = argv[1];
    if (argc > 2) slow3d = atoi(argv[2]);
    std::string page = readFile(ROOT + "/web/index.html");
    snprintf(INDEX_PAGE, sizeof INDEX_PAGE, "%s", page.c_str());
    int s = listenLocal(PORT_EMU);
    std::thread([s] {
        for (;;) {
            int fd = accept(s, nullptr, nullptr);
            if (fd >= 0) std::thread(serve, fd).detach();
        }
    }).detach();
    setup();
    std::thread(generator).detach();
    printf("\n  Écran et commandes : http://127.0.0.1:%d\n  Page du téléphone  : http://127.0.0.1:%d\n  Ctrl+C pour arrêter.\n\n", PORT_EMU, PORT_WEB);
    fflush(stdout);
    for (;;) loop();
}
