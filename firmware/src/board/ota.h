// Mise à jour du firmware par le câble USB, envoyée par l'appli de l'autoradio (deux emplacements : ota_0 / ota_1).
//   OTA <taille> <md5>   puis   OTAD <position> <crc32 hexa> <base64>  (3 Ko par ligne,
//   réponse « [OTA] ok <octets reçus> »)   puis   OTAEND
#pragma once
#include <Arduino.h>

namespace ota {
bool command(const String& line);   // vrai si la ligne était une commande OTA
bool active();
}
