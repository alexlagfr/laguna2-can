// Waveshare ESP32-S3-Touch-LCD-7B : dalle RGB 1024x600 en double tampon et expandeur d'E/S.
#pragma once
#include <stdint.h>

namespace io {
void begin();
void pin(uint8_t n, bool high);
void backlight(uint8_t percent);
}

namespace display {
bool begin();
uint16_t* buffer(int i);   // 0 ou 1
int backIndex();
bool setPixelClock(uint32_t hz);
void health(uint32_t& late, uint32_t& worstGapUs, uint32_t& worstCopyUs, uint32_t& slow, uint32_t& avgUs);   // remet à zéro
void resyncIfNeeded();      // à appeler dans la boucle : recale l'image après un raté
void resyncAfterFlash();   // une écriture en Flash a masqué les interruptions
void waitBlank();          // attend le retour vertical (avant une écriture en Flash)
int slowTimes(uint32_t* ms, int n);     // instants (millis) des dernières copies lentes, de la plus ancienne
int lastGlitches(uint32_t* ms, int n);   // instants (millis) des derniers ratés d'image, du plus récent
void present();            // affiche le tampon arrière au prochain balayage
}
