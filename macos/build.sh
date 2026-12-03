#!/bin/bash
# Construit Pong 3D.app sans ouvrir Xcode.
# Prérequis : Xcode Command Line Tools (swiftc + Metal).
# L'ancienne application n'est jamais effacée : elle est déplacée dans
# macos/.previous-builds/ (une copie déjà ouverte continue de tourner).
# Toutes les ressources sont copiées AVANT la signature. Rien n'est ajouté après.
set -euo pipefail
cd "$(dirname "$0")/.."
swift build -c release --product Pong3D
APP="macos/Pong 3D.app"
if [ -e "$APP" ]; then
    mkdir -p macos/.previous-builds
    mv "$APP" "macos/.previous-builds/Pong 3D-$(date +%Y%m%d-%H%M%S).app"
fi
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/fonts" "$APP/Contents/Resources/text"
cp .build/release/Pong3D "$APP/Contents/MacOS/Pong-3D"
cp macos/Info.plist "$APP/Contents/Info.plist"
chmod +x "$APP/Contents/MacOS/Pong-3D"

copy_tree() {
    local src="$1" dest="$2"
    if [ -d "$src" ]; then
        mkdir -p "$dest"
        cp -R "$src"/. "$dest"/
    fi
}

# Polices OFL (Audiowide, Exo 2) et leurs licences.
cp assets/fonts/*.ttf assets/fonts/OFL-*.txt "$APP/Contents/Resources/fonts/"
copy_tree assets/textures-cc0 "$APP/Contents/Resources/textures-cc0"
copy_tree assets/hdri-cc0 "$APP/Contents/Resources/hdri-cc0"
copy_tree assets/planete "$APP/Contents/Resources/planete"
copy_tree assets/text "$APP/Contents/Resources/text"
if [ -f assets/icon/AppIcon.icns ]; then
    cp assets/icon/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"
fi

shopt -s nullglob
for extra in assets/intro* assets/logo* assets/krackhead*; do
    if [ -d "$extra" ]; then
        copy_tree "$extra" "$APP/Contents/Resources/$(basename "$extra")"
    else
        cp -R "$extra" "$APP/Contents/Resources/"
    fi
done
for metallib in .build/release/*.metallib .build/release/*/*.metallib; do
    cp "$metallib" "$APP/Contents/Resources/"
done
shopt -u nullglob

# Refus d'assemblage si le nom interdit apparaît (texte ou binaire). Avant la signature.
if grep -R -i -n kraken \
    "$APP/Contents/MacOS" \
    "$APP/Contents/Info.plist" \
    "$APP/Contents/Resources/text" \
    "$APP/Contents/Resources/fonts" \
    "$APP/Contents/Resources"/intro* \
    "$APP/Contents/Resources"/logo* \
    "$APP/Contents/Resources"/krackhead* \
    2>/dev/null; then
    echo "Refus d'assemblage : « Kraken » est interdit. Le studio est Krackhead Productions." >&2
    exit 1
fi

codesign --force --sign - --identifier ca.crackheads.pong3d "$APP"
codesign --verify --deep --strict --verbose=2 "$APP"
echo "Application prête : $APP"
echo "Lancement : open \"$APP\""
