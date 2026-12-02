#!/bin/bash
# Compile la DÉMO à partir de steam-prep-20261130/demo-src/ seulement.
# N'utilise PAS macos/build.sh. Ne touche pas à macos/Pong 3D.app ni à macos/wip.
set -euo pipefail
PREP="$(cd "$(dirname "$0")/.." && pwd)"
SRC="$PREP/demo-src"
cd "$SRC"
swift build -c release --product Pong3D
APP="$PREP/demo/Pong 3D Démo.app"
# On remplace seulement notre propre paquet de démo.
if [ -e "$APP" ]; then rm -rf "$APP"; fi
mkdir -p "$APP/Contents/MacOS" \
         "$APP/Contents/Resources/fonts" \
         "$APP/Contents/Resources/text" \
         "$APP/Contents/Resources/characters" \
         "$APP/Contents/Resources/planete" \
         "$APP/Contents/Resources/textures-cc0"
cp "$SRC/.build/release/Pong3D" "$APP/Contents/MacOS/Pong-3D"
sed -e 's#<string>Pong 3D</string>#<string>Pong 3D Démo</string>#' "$SRC/macos/Info.plist" > "$APP/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier com.crackheads.pong3d.demo" "$APP/Contents/Info.plist" 2>/dev/null || true
/usr/libexec/PlistBuddy -c "Set :CFBundleName Pong 3D Démo" "$APP/Contents/Info.plist" 2>/dev/null || true
cp "$SRC/assets/fonts/"*.ttf "$SRC/assets/fonts/"OFL-*.txt "$APP/Contents/Resources/fonts/"
if [ -f "$SRC/assets/icon/AppIcon.icns" ]; then cp "$SRC/assets/icon/AppIcon.icns" "$APP/Contents/Resources/AppIcon.icns"; fi
if [ -f "$SRC/assets/text/briefing_fr.txt" ]; then cp "$SRC/assets/text/briefing_fr.txt" "$APP/Contents/Resources/text/"; fi
if [ -f "$SRC/assets/text/stories.json" ]; then cp "$SRC/assets/text/stories.json" "$APP/Contents/Resources/text/"; fi
if [ -f "$SRC/LICENCES.md" ]; then cp "$SRC/LICENCES.md" "$APP/Contents/Resources/"; fi
if [ -f "$SRC/assets/LICENCES-textures.txt" ]; then cp "$SRC/assets/LICENCES-textures.txt" "$APP/Contents/Resources/"; fi
if ls "$SRC/design/characters/"[0-9][0-9]-*.png >/dev/null 2>&1; then
    cp "$SRC/design/characters/"[0-9][0-9]-*.png "$APP/Contents/Resources/characters/"
fi
if [ -d "$SRC/assets/planete" ]; then
    cp "$SRC/assets/planete/"*.jpg "$SRC/assets/planete/LICENCE.txt" "$APP/Contents/Resources/planete/" 2>/dev/null || true
fi
# Textures CC0 (auto-contenu). On copie les cartes et les notices, pas le script de téléchargement.
if [ -d "$SRC/assets/textures-cc0" ]; then
    rsync -a --exclude 'fetch.py' "$SRC/assets/textures-cc0/" "$APP/Contents/Resources/textures-cc0/"
fi
chmod +x "$APP/Contents/MacOS/Pong-3D"
echo "DÉMO prête : $APP"
