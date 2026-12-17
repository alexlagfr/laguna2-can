#!/bin/sh
# À relancer (après make_sprites.sh) quand le modèle, les couleurs, l'éclairage ou les vues changent.
set -e
cd "$(dirname "$0")/.."
mkdir -p .build
.venv/bin/python -m ziglang c++ -O2 -std=gnu++17 -o .build/make_anim tools/make_anim.cpp src/core/car3d.cpp src/core/gfx.cpp
.build/make_anim > .build/anim_raw.bin
.venv/bin/python -I tools/pack_anim.py .build/anim_raw.bin src/assets/car_anim.bin src/assets/car_anim_stamp.h
rm .build/anim_raw.bin
