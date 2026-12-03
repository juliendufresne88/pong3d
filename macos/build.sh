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
# Metallib optionnel : au lancement, le binaire le charge au lieu de compiler la source.
if command -v xcrun >/dev/null 2>&1 && xcrun -sdk macosx metal --version >/dev/null 2>&1; then
    python3 - << 'PY'
from pathlib import Path
src = Path("macos/Sources/Pong3D/Renderer.swift").read_text()
start = src.index('private let shaderSrc = """') + len('private let shaderSrc = """')
end = src.index('"""', start)
Path("/tmp/Pong3D.metal").write_text(src[start:end].lstrip("\n"))
PY
    xcrun -sdk macosx metal -c /tmp/Pong3D.metal -o /tmp/Pong3D.air
    xcrun -sdk macosx metallib /tmp/Pong3D.air -o "$APP/Contents/Resources/Pong3D.metallib"
fi
# Polices OFL (Audiowide, Exo 2) et leurs licences.
cp assets/fonts/*.ttf assets/fonts/OFL-*.txt "$APP/Contents/Resources/fonts/"
chmod +x "$APP/Contents/MacOS/Pong-3D"
echo "Application prête : $APP"
echo "Lancement : open \"$APP\""
