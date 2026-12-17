# Laguna — appli pour l'autoradio Android

Lanceur (écran d'accueil) plein écran pour un autoradio Android 9 en 1024 x 600 (MediaTek AC8257, pile CarPlay
AutoChips), relié en USB à l'écran ESP32 du tableau de bord ([../firmware](../firmware)). Aucune donnée n'est
jamais envoyée à la voiture : l'écran reste en écoute seule sur le CAN, l'autoradio ne parle qu'à l'écran.

- **Accueil** : heure, météo (Open-Meteo, position arrondie à ~1 km), carburant, consommation, moteur, Laguna en 3D
  (ouvrants, feux, clignotants animés, rotation au doigt, roule quand la voiture avance), applis favorites.
- **Voiture** : ouvrants, verrouillage, ceinture, feux, régulateur, kilométrage, volant.
- **Carburant** : réservoir, autonomie, conso instantanée, trajet, moyenne depuis la remise à zéro.
- **Musique** : titre, artiste et commandes de l'iPhone, relayés par l'écran (Bluetooth AMS).
- **CarPlay** : l'image CarPlay affichée dans une case de l'appli (`CarplayManager.startVideo` sur notre surface,
  tactile renvoyé par `updateTouchScreen`). Disposition réglable (côté, largeur du panneau, blocs affichés et leur
  ordre), plein écran (bouton « Réduire » visible 5 s, puis par appui à 3 doigts, ou touche retour). La résolution
  demandée à l'iPhone suit la taille de la case (reconnexion de quelques secondes) et est réappliquée au démarrage.
  Si l'appli CarPlay d'origine s'ouvre, la Laguna la remplace.
- **Applis** : toutes les applis ; appui long = favori de l'accueil.
- **Réglages** : réglages de l'écran du tableau de bord par onglets (affichage, pages, bandeau du haut, conduite,
  alertes), mise à jour du firmware de l'écran par l'USB, redémarrage de l'écran, partage de connexion, Home Assistant.

Autres fonctions :

- **Partage de connexion** : sans internet, l'appli active le Bluetooth et relance le partage de connexion (PAN) de
  l'iPhone appairé (premier iPhone trouvé, ou le nom réglé).
- **Mise du contact** : retour sur l'accueil du lanceur, même si CarPlay s'ouvre tout seul.
- **Volume** de l'autoradio affiché sur l'écran (0 à 40).

Fonctionnement : service au premier plan (`CockpitService`) lancé au démarrage ; liaison USB `ScreenLink`
(CH343 = CDC-ACM, 921600 bauds, DTR/RTS au repos pour ne pas redémarrer l'ESP32). Protocole : lignes
`HTTP GET /api/telemetry` → `[HTTP] GET /api/telemetry -> 200 | n octets | {json}`, télémétrie 5 fois par seconde.
Mise à jour de l'écran : `OTA`, blocs `OTAD` (position, CRC), `OTAEND`, environ 10 minutes.

L'autoradio visé est en build userdebug (root par `su`) : l'appli s'en sert pour autoriser les statistiques
d'usage (détection de l'appli CarPlay d'origine) et relancer le service CarPlay. Les API AutoChips sont appelées
par réflexion (`/system/framework/autochips-framework.jar`).

Home Assistant (facultatif) : adresse et jeton dans `ha.properties` à la racine (`url=...`, `token=...`), fichier
privé exclu du dépôt.

## Compiler

    export JAVA_HOME=<JDK 21>   ANDROID_HOME=<SDK Android>
    ./gradlew assembleDebug        # -> app/build/outputs/apk/debug/app-debug.apk

Installer : copier l'APK sur une clé USB et l'ouvrir sur l'autoradio, ou `adb install -r` (débogage USB/Wi-Fi).
Puis Paramètres Android → Applis par défaut → Appli d'accueil → **Laguna**.
