// Journal horodaté des événements (Bluetooth, requêtes, animations, flash...) pour retrouver
// ce qui coïncide avec les copies lentes de l'affichage. Lu par la commande série STAT.
#pragma once
#include <stdint.h>

void trace(const char* fmt, ...);
void traceDump();   // imprime les événements et les copies lentes des 2 dernières minutes
