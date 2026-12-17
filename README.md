# Renault Laguna II — bus CAN décodé

Les trames CAN d'une Renault Laguna II phase 2, décodées **en écoute seule**, et les outils pour les retrouver sur
votre voiture : régime, vitesses, carburant dans le réservoir, débit de carburant, kilométrage, ouvrants,
verrouillage, ceinture, feux, clignotants, frein à main, régulateur, volant, etc.

Ce travail vient d'un écran ajouté dans une Laguna II phase 2 de 2006 (2.0 16V, boîte manuelle). Il devrait valoir
pour les autres Laguna II phase 2, peut-être avec des différences selon le moteur et les options : vérifiez sur la
vôtre avant de vous y fier.

- **[CAN.md](CAN.md)** : toutes les trames, octet par octet, avec leur niveau de fiabilité.
- **[esp32_sniffer/](esp32_sniffer/esp32_sniffer.ino)** : renifleur ESP32 en écoute seule.
- **[tools/](tools/)** : écoute, recherche des octets qui changent, affichage en direct.
- **[examples/roulage_20s.log](examples/roulage_20s.log)** : 20 secondes enregistrées en roulant.
- **[firmware/](firmware/)** : l'écran du tableau de bord (ESP32-S3, dalle 800 x 480) qui affiche tout ça.
- **[autoradio/](autoradio/)** : l'appli lanceur pour l'autoradio Android, reliée en USB à l'écran.

## L'écran et l'autoradio

**Écran ESP32-S3** ([firmware/](firmware/)) : compteur, compte-tours, rapport engagé, carburant et autonomie,
consommation, régulateur, ouvrants et feux sur une Laguna en 3D animée, température extérieure, musique de l'iPhone
(Bluetooth AMS), alertes. Il reste en écoute seule sur le CAN. Presque tout se règle depuis l'autoradio : couleur
d'accent, pages affichées, cases de l'accueil, bandeau du haut, capacité du réservoir, seuils d'alerte, durées.
Mise à jour du firmware par l'USB de l'autoradio.

**Appli autoradio Android** ([autoradio/](autoradio/)) : lanceur plein écran pour un autoradio Android
1024 x 600 (MediaTek / AutoChips). Accueil (heure, météo, carburant, conso, moteur, Laguna en 3D qui roule),
pages Voiture, Carburant, Musique, **CarPlay intégré dans une case** (à côté d'un panneau Laguna, ou en plein
écran à la bonne résolution), réglages de l'écran, partage de connexion Bluetooth de l'iPhone rétabli tout seul,
retour au lanceur à la mise du contact.

**Le modèle 3D de la voiture n'est pas fourni** (droits de redistribution) : placez votre propre modèle `.glb`
dans `firmware/tools/model_src/` et générez les fichiers comme expliqué dans [firmware/README.md](firmware/README.md).
Sans lui, le firmware et l'appli ne compilent pas.

## Sécurité

**N'émettez rien sur ce bus.** Des requêtes de diagnostic y ont bloqué deux fois le combiné en « NO PROG ». Le
renifleur fourni utilise le mode écoute seule de l'ESP32 : il n'envoie aucune trame, pas même d'acquittement.
Vous restez responsable de ce que vous branchez sur votre voiture.

## Matériel

- Un ESP32 ou ESP32-S3 et un transceiver CAN 3,3 V (SN65HVD230, TJA1051T/3...).
- Prise OBD : **broche 6 = CAN-H**, **broche 14 = CAN-L**, broche 4 ou 5 = masse.
- Bus à **250 kbit/s**, identifiants 11 bits.

Flashez `esp32_sniffer/esp32_sniffer.ino` (Arduino IDE ou PlatformIO, cœur ESP32 d'Espressif) après avoir réglé les
broches `CAN_TX` et `CAN_RX`. Le renifleur écrit une ligne par trame qui change, à 921 600 bauds :

    123456 766 04 16 10 FF 00 A4 01 01

## Outils (Python 3, Linux ou macOS, sans dépendance)

Le port série se choisit avec `CAN_PORT` (par défaut `/dev/ttyACM0`).

| Commande | Usage |
|---|---|
| `python3 tools/can_live.py` | Page web en direct sur http://localhost:8790 : toutes les valeurs décodées |
| `python3 tools/can_scan.py direct` | La même chose dans le terminal |
| `python3 tools/can_scan.py changements` | Affiche chaque octet qui change, au moment où il change : actionnez une commande pour la trouver |
| `python3 tools/can_scan.py capture fichier.log 60` | Enregistre 60 s |
| `python3 tools/can_scan.py bilan fichier.log` | Résume les identifiants et les octets qui varient |
| `python3 tools/can_scan.py photo fichier.txt` | État de tous les identifiants à l'instant, à comparer avant et après une action |
| `python3 tools/can_event.py fichier.log 80` | Écoute 80 s puis liste les changements dans l'ordre |

`bilan` fonctionne aussi sans matériel : `python3 tools/can_scan.py bilan examples/roulage_20s.log`.

**Méthode pour trouver une commande** : lancez `changements`, attendez « Prêt », puis faites la même action deux
ou trois fois, espacées d'une quinzaine de secondes. L'octet qui suit votre rythme est le bon.

## Contribuer

Une autre motorisation, une trame identifiée, une échelle vérifiée : ouvrez une issue ou une pull request en
précisant la voiture (année, moteur, options) et comment vous l'avez vérifié.

## English summary

Decoded CAN frames of a Renault Laguna II phase 2 (OBD pins 6/14, 250 kbit/s, 11-bit IDs), found in **listen-only**
mode: engine speed, speeds, fuel level in litres, fuel flow, odometer, doors, locking, seat belt, lights, handbrake,
cruise control and more. See [CAN.md](CAN.md) (in French: `oN` = byte N). Never transmit diagnostic requests on this
bus: it locked the instrument cluster in "NO PROG" twice. Tools are Python 3 without dependencies; the ESP32 sniffer
is in `esp32_sniffer/`. The repository also holds the ESP32-S3 dashboard firmware (`firmware/`) and the Android
head-unit launcher app with embedded CarPlay (`autoradio/`); the 3D car model is not included.

## Licence

MIT, voir [LICENSE](LICENSE). Renault et Laguna sont des marques de Renault, sans lien avec ce projet.
