// Mémoire NVS remplacée par un fichier
#pragma once
#include <Arduino.h>
class Preferences {
public:
    bool begin(const char* ns, bool readOnly);
    void end() {}
    size_t putBytes(const char* key, const void* d, size_t n);
    size_t getBytesLength(const char* key);
    size_t getBytes(const char* key, void* d, size_t n);
    // seuls les réglages de l'ancien firmware passent par là : absents sur PC
    uint16_t getUShort(const char*, uint16_t d) { return d; }
    uint8_t getUChar(const char*, uint8_t d) { return d; }
    bool getBool(const char*, bool d) { return d; }
    uint32_t getUInt(const char*, uint32_t d) { return d; }
    float getFloat(const char*, float d) { return d; }
    String getString(const char*, const char* d) { return d; }
private:
    std::string path;
};
