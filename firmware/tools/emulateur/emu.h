// Points d'accroche de la boucle du firmware dans l'émulateur
#pragma once
namespace emu {
void debutImage();
void finImage(bool changed);   // ralentit à la vitesse estimée de la carte
}
