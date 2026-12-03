#!/bin/bash
# Produit un Pong3D.metallib que MetalShaderLibrary charge au démarrage.
# Sans ce fichier, le client compile la source embarquée (repli).
# Usage, sur Mac avec les Command Line Tools :
#   macos/compile-metallib.sh chemin/vers/Pong3D.metal
set -euo pipefail
cd "$(dirname "$0")/.."
src="${1:-}"
if [[ -z "$src" || ! -f "$src" ]]; then
  echo "Pas de source .metal : le repli source reste actif."
  echo "Usage : macos/compile-metallib.sh Pong3D.metal"
  exit 0
fi
mkdir -p macos/Shaders
air="macos/Shaders/Pong3D.air"
out="macos/Shaders/Pong3D.metallib"
xcrun -sdk macosx metal -std=metal4.0 -c "$src" -o "$air"
xcrun -sdk macosx metallib "$air" -o "$out"
rm -f "$air"
echo "metallib prêt : $out"
