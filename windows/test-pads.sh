#!/bin/bash
# Deux manettes XInput simulées : chaque manette commande son joueur.
# Réutilise les objets du cœur compilés par windows/build.sh.
set -euo pipefail
cd "$(dirname "$0")/.."
OUT="${1:-/tmp/pong3d-smoke}"
mkdir -p "$OUT"
mapfile -t found < <(find windows/build/CMakeFiles/Pong3D.dir -path "*/core/src/*.c.obj" | sort)
if [ "${#found[@]}" -eq 0 ]; then
  echo "Objets du cœur Windows absents : lancer windows/build.sh" >&2
  exit 1
fi
ZLIB="${PG_PAD_ZLIB:--lz}"
x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -Werror -Wno-unused-function -static -DUNICODE -D_UNICODE -DNOMINMAX \
  -Icore/include -Icore/src -o "$OUT/test_pads.exe" windows/tests/test_pads.cpp "${found[@]}" \
  -lws2_32 -lwinmm "$ZLIB"
timeout 60 xvfb-run -a wine "$OUT/test_pads.exe"
