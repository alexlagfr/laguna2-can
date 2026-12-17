// API sans réseau : mêmes routes et même interface que le WebServer Arduino, mais les requêtes
// arrivent par le câble USB (série) : PC aujourd'hui, autoradio demain. Plus de Wi-Fi sur la carte.
#pragma once
#include <Arduino.h>
#include <functional>
#include <string>
#include <vector>

enum ApiMethod { API_ANY, API_GET, API_POST, API_DELETE };
#ifndef CONTENT_LENGTH_UNKNOWN
#define CONTENT_LENGTH_UNKNOWN ((size_t)-1)
#endif

class Api {
public:
    typedef std::function<void()> Fn;
    void on(const char* path, Fn fn) { routes.push_back({path, API_ANY, fn}); }
    void on(const char* path, ApiMethod m, Fn fn) { routes.push_back({path, m, fn}); }

    bool hasArg(const char* k) const {
        for (auto& a : args) if (a.first == k) return true;
        return false;
    }
    String arg(const char* k) const {
        for (auto& a : args) if (a.first == k) return String(a.second.c_str());
        return String();
    }
    void sendHeader(const char*, const char*) {}
    void setContentLength(size_t) {}
    void send(int c, const char*, const char* body) { code = c; out += body; }
    void send(int c, const char* t, const String& body) { send(c, t, body.c_str()); }
    void sendContent(const char* d, size_t n) { out.append(d, n); }
    void sendContent(const String& s) { out += s.c_str(); }

    // "GET /api/page?p=1" + corps éventuel ; renvoie le code HTTP, la réponse dans body()
    int handle(const char* method, const char* target, const char* body) {
        ApiMethod m = !strcmp(method, "GET") ? API_GET : !strcmp(method, "POST") ? API_POST
                    : !strcmp(method, "DELETE") ? API_DELETE : API_ANY;
        std::string t = target, path = t.substr(0, t.find('?'));
        args.clear();
        out.clear();
        code = 404;
        size_t q = t.find('?');
        while (q != std::string::npos) {
            size_t next = t.find('&', q + 1);
            std::string kv = t.substr(q + 1, next == std::string::npos ? std::string::npos : next - q - 1);
            size_t eq = kv.find('=');
            args.push_back({kv.substr(0, eq), eq == std::string::npos ? "" : kv.substr(eq + 1)});
            q = next;
        }
        if (body && *body) args.push_back({"plain", body});
        for (auto& r : routes)
            if (r.path == path && (r.m == API_ANY || r.m == m)) {
                r.fn();
                return code;
            }
        out = "{\"status\":\"not found\"}";
        return code;
    }
    const std::string& body() const { return out; }

private:
    struct Route { std::string path; ApiMethod m; Fn fn; };
    std::vector<Route> routes;
    std::vector<std::pair<std::string, std::string>> args;
    std::string out;
    int code = 404;
};
