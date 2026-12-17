#!/bin/bash
# Compile le simulateur et rend les écrans en PNG dans le dossier donné (défaut : ./captures)
set -e
cd "$(dirname "$0")/.."
OUT="${1:-captures}"
mkdir -p "$OUT" .build
.venv/bin/python -m ziglang c++ -O2 -std=gnu++17 -Wall -o .build/sim tools/sim.cpp src/core/*.cpp
.build/sim "$OUT"
.venv/bin/python - "$OUT" <<'PY'
import glob, os, sys
from PIL import Image
for f in glob.glob(sys.argv[1] + '/*.ppm'):
    Image.open(f).save(f[:-4] + '.png'); os.remove(f)
PY
