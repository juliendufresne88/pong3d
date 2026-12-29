#!/bin/bash
# Copie les assets du jeu à côté d'un binaire Windows (exe de build ou pack).
# Polices OFL Audiowide et Exo 2, licences, textures, planète, boissons, audio.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
DEST="${1:-}"
if [ -z "$DEST" ]; then
    echo "usage : bash windows/stage-assets.sh <dossier-destination>" >&2
    exit 1
fi
mkdir -p "$DEST/assets"

copy_tree() {
    local src="$1" dst="$2"
    if [ -d "$src" ]; then
        rm -rf "$dst"
        mkdir -p "$(dirname "$dst")"
        cp -R "$src" "$dst"
    fi
}

copy_tree "$ROOT/assets/fonts" "$DEST/assets/fonts"
copy_tree "$ROOT/assets/textures-cc0" "$DEST/assets/textures-cc0"
copy_tree "$ROOT/assets/hdri-cc0" "$DEST/assets/hdri-cc0"
copy_tree "$ROOT/assets/planete" "$DEST/assets/planete"
copy_tree "$ROOT/assets/drinks" "$DEST/assets/drinks"
copy_tree "$ROOT/assets/audio" "$DEST/assets/audio"

need_asset() {
    if [ ! -e "$1" ]; then
        printf 'assets incomplets : %s\n' "$1" >&2
        exit 1
    fi
}
need_asset "$DEST/assets/fonts/Audiowide-Regular.ttf"
need_asset "$DEST/assets/fonts/Exo2.ttf"
need_asset "$DEST/assets/fonts/OFL-Audiowide.txt"
need_asset "$DEST/assets/fonts/OFL-Exo2.txt"
echo "Assets Windows : $DEST/assets"
