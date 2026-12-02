#!/bin/bash
# Construit Pong 3D.app sans ouvrir Xcode.
# Prérequis : Xcode Command Line Tools (swiftc + Metal).
# v2 : l'ancienne application n'est jamais effacée ; elle est déplacée dans
# macos/.previous-builds/ (une copie déjà ouverte continue de tourner).
set -euo pipefail
cd "$(dirname "$0")/.."
swift build -c release --product Pong3D
APP="macos/Pong 3D.app"
if [ -e "$APP" ]; then
    mkdir -p macos/.previous-builds
    mv "$APP" "macos/.previous-builds/Pong 3D-$(date +%Y%m%d-%H%M%S).app"
fi
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/fonts"
cp .build/release/Pong3D "$APP/Contents/MacOS/Pong-3D"
cp macos/Info.plist "$APP/Contents/Info.plist"
# Polices OFL (Audiowide, Exo 2) et leurs licences.
cp assets/fonts/*.ttf assets/fonts/OFL-*.txt "$APP/Contents/Resources/fonts/"
chmod +x "$APP/Contents/MacOS/Pong-3D"
echo "Application prête : $APP"
echo "Lancement : open \"$APP\""
