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

# -std=metal4.0 seulement si le compilateur du SDK l'accepte.
# Sinon, standard par défaut, comme macos/build.sh.
metal_std=()
probe_dir="$(mktemp -d)"
probe_src="$probe_dir/probe.metal"
probe_air="$probe_dir/probe.air"
printf '%s\n' '#include <metal_stdlib>' 'using namespace metal;' > "$probe_src"
if xcrun -sdk macosx metal -std=metal4.0 -c "$probe_src" -o "$probe_air" >/dev/null 2>&1; then
  metal_std=(-std=metal4.0)
fi
rm -rf "$probe_dir"

if [[ ${#metal_std[@]} -gt 0 ]]; then
  xcrun -sdk macosx metal "${metal_std[@]}" -c "$src" -o "$air"
else
  xcrun -sdk macosx metal -c "$src" -o "$air"
fi
xcrun -sdk macosx metallib "$air" -o "$out"
rm -f "$air"
echo "metallib prêt : $out"
