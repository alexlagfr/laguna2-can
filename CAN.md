# Trames CAN décodées — Renault Laguna II phase 2

Relevé sur une Laguna II phase 2 de 2006 (2.0 16V F4R, boîte manuelle 5 vitesses), prise OBD broches 6 et 14,
**250 kbit/s, identifiants 11 bits**, environ 570 trames par seconde, 23 identifiants. Tout a été obtenu **en écoute
seule** : rien n'a été émis vers la voiture.

Conventions : `oN` = octet N (le premier est o0) ; `o0-1` = valeur 16 bits, poids fort en premier ; `& 0x10` = bit masqué.

**Fiabilité**
- **Confirmé** : comparé à l'affichage de la voiture (combiné, mode diagnostic du combiné) ou à une action répétée.
- **Sûr** : cohérent sur toutes les écoutes, valeurs physiquement évidentes.
- **Probable** : forte corrélation, unité ou échelle pas encore vérifiée.
- **Hypothèse** : à confirmer, ne pas s'y fier.

## Moteur

| ID | Octets | Signification | Formule | Fiabilité |
|---|---|---|---|---|
| `0FA` | o0-1 | Régime moteur | valeur / 8 tr/min | Confirmé |
| `0FA` | o3 | Papillon | valeur × 100 / 255 % | Sûr |
| `0FA` | o4 & 0x40 | Pédale de frein appuyée | 1 = appuyée | Confirmé |
| `0FA` | o2 | Pression d'admission (brut) | monte à l'accélération, descend sous la valeur de ralenti au lever de pied | Probable, unité inconnue |
| `0FA` | o5, o6 | Suivent o2 de près | — | Hypothèse |
| `77A` | o0 | Température d'eau | valeur − 40 °C | Confirmé |
| `77A` | o1 | **Compteur de carburant injecté** | tourne en boucle sur 256 ; environ 80 µL par pas | Confirmé (débit identique au mode diag du combiné), échelle à étalonner |
| `77A` | o3 | 0x81 moteur tournant | — | Hypothèse |
| `77A` | o4 | Régulateur / limiteur | 0x12 régulateur actif, 0x06 limiteur actif, 0x02 pause (avec consigne), bit 0x10 régulateur sélectionné, bit 0x08 limiteur sélectionné, 0x00 arrêt | Confirmé |
| `77A` | o7 | Consigne du régulateur / limiteur | km/h (30 à 240 ; 0xFE = aucune) | Confirmé |
| `063` | o7 | Température d'air d'admission | valeur − 40 °C (21 °C à 110 km/h, 60 °C au ralenti moteur chaud) | Probable |
| `063` | o4 | Suit le débit de carburant (r = 0,95) | — | Hypothèse : charge ou masse d'air |
| `1BA` | o1 | Copie de `0FA` o2 | — | Probable |
| `1BA` | o3 | Varie à l'inverse du papillon | — | Hypothèse |

**Débit de carburant** : nombre de pas de `77A` o1 par seconde × 80 µL × 3600 = L/h (environ 1,1 à 1,2 L/h au ralenti
moteur chaud). **Consommation** : litres ÷ km × 100.

## Roulage

| ID | Octets | Signification | Formule | Fiabilité |
|---|---|---|---|---|
| `741` | o0-1 | Vitesse réelle | valeur / 100 km/h | Confirmé |
| `741` | o2-3 | Distance parcourue | 0,1 m par pas, boucle à 65 536 | Sûr (1 886 m contre 1 897 m intégrés depuis la vitesse) |
| `741` | o5 & 0x40 | Pédale de frein (copie) | — | Sûr |
| `731` | o5-6 | **Vitesse affichée au compteur** | valeur / 100 km/h (environ 4 % au-dessus de la vitesse réelle) | Sûr |
| `711` | o6 | Vitesse compteur | valeur × 2 ≈ km/h | Probable |
| `101` | o0-1, o2-3, o4-5 | Vitesses de trois roues (ABS) | valeur / 100 km/h | Sûr |
| `101` | o6 & 0x20 | Pédale de frein (copie) | — | Sûr |
| `101` | o7 | **Accélération longitudinale** | (valeur − 200) × 0,0525 m/s² environ | Probable (r = 0,98 avec la dérivée de la vitesse) |
| `201` | o4-5 | Angle du volant | bit 15 = signe (1 = droite), (valeur & 0x7FFF) / 10 degrés ; 0x0000 et 0xFFFF = indisponible | Confirmé |
| `203` | o0-1 | Copie de l'angle du volant | — | Sûr |
| `301` | o0-1, o2-3, o4-5 | Trois mesures signées de l'ESP, liées au virage (lacet, accélération latérale ?) | entiers signés 16 bits | Probable, unités inconnues |
| `766` | o5 & 0x0F | Boîte | 0x04 point mort, 0x05 rapport engagé | Confirmé |
| `386` | o5 & 0x02 | Marche arrière | 1 = engagée | Confirmé |
| `711` | o0 & 0x04 ou o1 & 0x04 | Frein à main serré | — | Confirmé |

Le rapport engagé n'est pas sur le bus : il se déduit du rapport vitesse / régime.

## Habitacle et carrosserie

| ID | Octets | Signification | Fiabilité |
|---|---|---|---|
| `766` | o0 & 0x08 / 0x10 / 0x20 / 0x40 / 0x80 | Porte avant gauche / avant droite / arrière gauche / arrière droite / coffre ouvert | Confirmé |
| `766` | o2 & 0x10 | **Portes verrouillées** (1) ou déverrouillées (0) | Confirmé |
| `766` | o0 & 0x04 | Feux de position | Confirmé |
| `766` | o5 & 0x80 | Feux de croisement | Confirmé |
| `766` | o5 & 0x40 | Feux de route | Confirmé |
| `766` | o7 & 0x10 / 0x20 | Clignotant gauche / droit (suit le rythme réel du clignotant) | Confirmé |
| `5EC` | o4 & 0x02 | Antibrouillards avant | Confirmé |
| `711` | o5 & 0x08 | Antibrouillard arrière | Confirmé |
| `731` | o4 & 0x01 | **Ceinture conducteur débouclée** (1) ou bouclée (0) | Confirmé |
| `7B1` | o1 | Bouton de synthèse vocale au volant : 0x80 appuyé | Confirmé |
| `75E` | o1 | 0xFF feux allumés, 0x00 éteints (éclairage du combiné ?) | Hypothèse |

**Capot** : aucune trame trouvée.

## Combiné

| ID | Octets | Signification | Fiabilité |
|---|---|---|---|
| `711` | o7 & 0x7F | **Carburant dans le réservoir, en litres** | Confirmé (mode diag du combiné). Mesure brute : elle ballotte en roulant, il faut la lisser (médiane sur une minute) |
| `711` | o1-3 | **Kilométrage total**, 24 bits, en km | Confirmé |
| `7D1` | o0-2 | Kilométrage total (copie) | Sûr |
| `5EC` | o0-3 | Horloge de la voiture en secondes, 32 bits (ne s'arrête pas contact coupé) | Sûr (utile pour mesurer la durée d'un arrêt) |

## Ce qui n'est pas sur ce bus

- **Commande de verrouillage** (le geste lui-même) : seul l'état verrouillé / déverrouillé apparaît.
- **Radar de recul** : le boîtier se diagnostique sur la ligne K (broche 7) et ne diffuse rien sur ce bus.
- **Température extérieure, essuie-glaces, climatisation** : pas trouvés.
- Identifiants restés figés pendant nos essais : `449`, `49A`, `5E6`, `685`, `769`, `7A3`, `7D6`.
- `386` o1-4 change à chaque mise du contact puis reste fixe : peut-être un code d'antidémarrage ; il est masqué dans
  l'exemple fourni.

## Ne jamais émettre de diagnostic

Des requêtes de diagnostic envoyées sur ce bus (dont l'ouverture d'une session de programmation sur le boîtier
habitacle) ont **bloqué deux fois le combiné en « NO PROG »**. Tout ce qui est ici a été trouvé sans rien émettre :
gardez votre montage en écoute seule (`TWAI_MODE_LISTEN_ONLY` sur ESP32).
