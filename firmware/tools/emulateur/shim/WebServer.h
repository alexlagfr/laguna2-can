// Petit serveur HTTP local avec l'interface du WebServer Arduino
#pragma once
#include <Arduino.h>
#include <functional>
#include <map>
#include <vector>
enum HTTPMethod { HTTP_ANY, HTTP_GET, HTTP_POST, HTTP_DELETE };
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
class WebServer {
public:
    typedef std::function<void()> Fn;
    WebServer(int) {}
    void on(const char* path, Fn fn) { routes.push_back({path, HTTP_ANY, fn}); }
    void on(const char* path, HTTPMethod m, Fn fn) { routes.push_back({path, m, fn}); }
    void onNotFound(Fn fn) { fallback = fn; }
    void begin();
    void handleClient();
    bool hasArg(const char* k) { return args.count(k); }
    String arg(const char* k) { return args.count(k) ? args[k] : String(); }
    void sendHeader(const char* k, const char* v) { extra += std::string(k) + ": " + v + "\r\n"; }
    void setContentLength(size_t n) { length = n; lengthSet = true; }
    void send(int code, const char* type, const char* body);
    void send(int code, const char* type, const String& body) { send(code, type, body.c_str()); }
    void send_P(int code, const char* type, const char* body) { send(code, type, body); }
    void sendContent(const char* d, size_t n);
    void sendContent(const String& s) { sendContent(s.c_str(), s.size()); }
private:
    struct Route { std::string path; HTTPMethod m; Fn fn; };
    std::vector<Route> routes;
    Fn fallback;
    std::map<std::string, String> args;
    std::string extra;
    size_t length = 0;
    bool lengthSet = false;
    int listener = -1, client = -1;
};
