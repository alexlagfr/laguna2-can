#!/bin/sh
# Compile le firmware pour le PC (à chaque fois : les modifications sont prises en compte) puis le lance.
#   tools/emulateur/lancer.sh [facteur de lenteur en dixièmes : 2200 = vitesse réelle de la carte, 0 = vitesse du PC]
set -e
cd "$(dirname "$0")/../.."
mkdir -p .build
echo "Compilation…"
.venv/bin/python -m ziglang c++ -O2 -std=gnu++17 -DEMULATEUR -Wno-nullability-completeness \
    -Itools/emulateur/shim -Itools/emulateur -I.pio/libdeps/cockpit/ArduinoJson/src \
    -o .build/emulateur tools/emulateur/emu.cpp src/core/*.cpp \
    src/board/main.cpp src/board/web.cpp src/board/canbus.cpp src/board/store.cpp src/board/trace.cpp -lpthread
exec .build/emulateur "$PWD" "${1:-2200}"
