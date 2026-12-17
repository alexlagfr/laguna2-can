# Laguna Cockpit

Firmware de l'écran 7" (Waveshare ESP32-S3, 1024×600) monté dans la casquette d'une Renault Laguna II Phase 2.
Réécrit à partir de zéro ; l'ancien projet est `~/cyd_obd2`.

**Le CAN est en écoute seule. Aucun code n'émet vers la voiture, et il ne faut pas en ajouter sans décision explicite.**

## Commandes

    pio run -t upload                  # compiler et flasher (/dev/ttyACM0)
    tools/sim.sh                       # rendre les écrans sur PC dans captures/
    .venv/bin/python -m ziglang c++ -std=gnu++17 -o .build/test test/test_decode.cpp src/core/decode.cpp src/core/assist.cpp && .build/test
    .venv/bin/python tools/serial_cmd.py "@5" "PAGE 2@3" "SIM DOOR FL@3" --shot capture.png

Série (921600) : `PAGE n`, `SIM DOOR FL|FR|RL|RR|HOOD|TRUNK|LOW|FOG|REV`, `SIM OFF`, `STAT`, `DUMP`, `SHOT`.
Ouvrir le port série redémarre la carte.

## USB et Bluetooth

**Plus de Wi-Fi sur la carte** (depuis le 14/12/2026) : même sans appareil connecté, il ralentissait la mémoire et l'image sautait
(copies d'affichage jusqu'à 1,9 ms pour 1,3 ms permises ; 0,8 ms au pire sans Wi-Fi). Les routes `/api/...` restent,
par le câble USB : `HTTP GET /api/settings`, `HTTP POST /api/settings {json}` (réponse `[HTTP] ... -> 200 | n octets | corps`).
Prévu : application sur l'autoradio Android reliée en USB. La page `web/index.html` ne sert plus qu'à l'émulateur ;
le panneau 2,8" (Wi-Fi) ne fonctionne plus. Bluetooth iPhone : « Laguna Cockpit ».
Le panneau 2,8" (`~/cyd_control_panel`) utilise `/api/settings`, `/api/telemetry`, `/api/body/simulate`, `/api/can/reset`.

## Organisation

- `src/core/` : indépendant de la carte (décodage CAN, dessin 2D, 3D, interface), testable sur PC
- `src/board/` : écran, CAN, Bluetooth, API par USB (`api.h`, `web.cpp`), réglages
- `web/index.html` : page du téléphone, embarquée dans le firmware
- `tools/make_mesh.py` (depuis `tools/model_src/laguna2_phase2.glb`), `tools/make_fonts.py` : génèrent `src/assets/`

## Retour à l'ancien firmware

    esptool --port /dev/ttyACM0 write_flash 0 backup/carte_avant_refonte_16MB.bin

## Rapport engagé

Déduit de la vitesse et du régime (`GearEstimator`), réglable dans l'onglet Réglages. Tout nouveau champ de `Settings`
s'ajoute à la fin de la structure, et `store::load` doit continuer à lire les enregistrements plus courts.

## Limites connues

- 3D : environ 5 images/s pendant un mouvement, image nette une fois posée.
- Non décodés : tension batterie, consommation, pression d'admission, température d'air, distances du radar.

## Mémoire : à ne pas défaire

La RAM interne est comptée. Garder les bandes de la 3D en PSRAM et les tampons d'écran à 20 lignes, réservés
avant le Bluetooth et le Wi-Fi. `STAT` (série) donne la RAM libre et les copies lentes de l'affichage.

## Piège connu

Core Arduino 3.1.2 : `serializeJson` dans un `String` fait redémarrer la carte (`strlen(nullptr)`).
Sérialiser dans un `std::string`. API par le port série : `HTTP GET /api/telemetry`.

Scintillement : `tools/serial_peek.py` lit les compteurs sans redémarrer la carte (`STAT`) et change la fréquence de
la dalle en direct (`PCLK 18`, non mémorisé ; 21 par défaut). `tools/car_preview.sh vue.png` vérifie le modèle 3D.

## Simulateur sur le PC

    .venv/bin/python tools/simulateur.py      # puis http://127.0.0.1:8760

Pilote la carte par l'USB sans la redémarrer (ouvrants, feux, conduite, pages, capture). Le fermer avant de flasher.

## Modèle 3D

**Non fourni dans ce dépôt** : le modèle utilisé ne peut pas être redistribué. Mettez le vôtre dans
`tools/model_src/laguna2_phase2.glb` (pièces nommées comme un mod GTA San Andreas : portes, capot, coffre, roues, feux),
puis générez `src/assets/car_mesh.h`, `car_sprites.h` et `car_anim.bin` avec `tools/make_mesh.py`
(numpy et pillow), `tools/make_sprites.sh` et `tools/make_anim.sh`. L'appli de l'autoradio reprend `car_mesh.h`
dans `app/src/main/cpp/assets/`.

## Rapport affiché

Plages sans trou, calculées à partir des valeurs de chaque rapport (limite à mi-chemin des voisins, ±25 % aux extrémités).

## Route défilante

Page Voiture, à partir de 3 km/h : plateau retiré, jantes repeintes (elles tournent) et pointillés par-dessus l'image fixe
(masque + copie sans route en PSRAM), environ 23 images/s. 

Sur la page Voiture il n'y a pas de pop-up : ouvrants, feux et recul s'animent dans la page.
Au-delà de 50 km/h (réglage `rearViewKmh`, 0 = jamais ; retour 8 km/h plus bas), la vue passe en 3/4 arrière.

Clignotants : rythme de la voiture si le signal CAN bat, sinon 400 ms. Trace série `[CLIGNO]`.

## Émulateur PC

    tools/emulateur/lancer.sh          puis http://127.0.0.1:8770 (page du téléphone : http://127.0.0.1:8771)

Compile le vrai firmware (`src/core`, `main.cpp`, `web.cpp`, `canbus.cpp`, `store.cpp`) avec un matériel simulé
(`tools/emulateur/`). Les commandes fabriquent des trames CAN ; les journaux `test/*.log` sont rejouables.
La lenteur de la carte est imitée en multipliant le temps de calcul du PC (220 par défaut, d'après ce que l'utilisateur observe sur la carte).
Non imités : Wi-Fi, Bluetooth, mémoire limitée, scintillement de la dalle. Réglages gardés dans `.build/emu_*`.

## Voiture à l'écran : vues pré-calculées

`tools/make_sprites.sh` (sur PC) rend 8 vues et leurs calques de lumière dans `src/assets/car_sprites.h` (2,3 Mo de flash).
L'écran les recopie : clignotants et freins peu coûteux.
La 3D en direct ne sert plus que pour plusieurs ouvrants ouverts ou le capot.
**Après toute modification du modèle, des couleurs ou de l'éclairage, relancer `tools/make_sprites.sh`.**

## Aides à la conduite (`src/core/assist.cpp`)

- Bandeau rouge : frein à main ou ouvrant à partir de 5 km/h.
- Moteur froid (eau < 60 °C) : zone rouge abaissée (passage à 3500), témoin de température bleu.
- Flèche verte à côté du rapport : au-delà de 2800 tr/min en conduite douce.
- Résumé de trajet à l'arrêt (20 s moteur tournant, 5 s moteur coupé), pages Accueil et Voiture. Perdu à la coupure
  de l'alimentation ; remis à zéro au départ suivant après 10 minutes moteur coupé.

Seuils réglables sur la page du téléphone, carte « Aides à la conduite ».

`tools/make_anim.sh` (après make_sprites) rend les animations (portes, coffre, vue arrière, recul, tour des phares) en
demi-résolution dans `src/assets/car_anim.bin` (4 Mo). La table `partitions.csv` n'a donc qu'une zone programme
(pas d'OTA) ; la zone des réglages (nvs) n'a pas bougé.
