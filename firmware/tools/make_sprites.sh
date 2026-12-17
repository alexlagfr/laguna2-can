#!/bin/sh
# À relancer après toute modification du modèle 3D, des couleurs ou de l'éclairage (car3d.cpp, car_mesh.h).
set -e
cd "$(dirname "$0")/.."
mkdir -p .build
[ -f src/assets/car_sprites.h ] || : > src/assets/car_sprites.h
.venv/bin/python -m ziglang c++ -O2 -std=gnu++17 -o .build/make_sprites tools/make_sprites.cpp src/core/car3d.cpp src/core/gfx.cpp
.build/make_sprites > .build/car_sprites.h
mv .build/car_sprites.h src/assets/car_sprites.h
