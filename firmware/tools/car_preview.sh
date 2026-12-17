#!/bin/bash
# tools/car_preview.sh sortie.png
set -e
cd "$(dirname "$0")/.."
mkdir -p .build
.venv/bin/python -m ziglang c++ -O2 -std=gnu++17 -o .build/car_preview tools/car_preview.cpp src/core/car3d.cpp src/core/gfx.cpp
.build/car_preview .build/car.ppm "$2"
.venv/bin/python -c "import sys; from PIL import Image; Image.open('.build/car.ppm').save(sys.argv[1])" "$1"
