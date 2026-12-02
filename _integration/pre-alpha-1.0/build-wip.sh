#!/bin/bash
# Version de travail (WIP) dans un bundle SÉPARÉ : macos/wip/Pong 3D WIP.app.
# Ne touche jamais à macos/Pong 3D.app (démo v1). L'ancien WIP est déplacé, pas effacé.
set -euo pipefail
cd "$(dirname "$0")/.."
swift build -c release --product Pong3D
APP="macos/wip/Pong 3D WIP.app"
if [ -e "$APP" ]; then
    mkdir -p macos/wip/.previous
    mv "$APP" "macos/wip/.previous/Pong 3D WIP-$(date +%Y%m%d-%H%M%S).app"
fi
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/fonts"
cp .build/release/Pong3D "$APP/Contents/MacOS/Pong-3D"
sed -e 's#<string>Pong 3D</string>#<string>Pong 3D WIP</string>#' macos/Info.plist > "$APP/Contents/Info.plist"
/usr/libexec/PlistBuddy -c "Set :CFBundleIdentifier com.crackheads.pong3d.wip" "$APP/Contents/Info.plist" 2>/dev/null || true
cp assets/fonts/*.ttf assets/fonts/OFL-*.txt "$APP/Contents/Resources/fonts/"
if [ -f assets/icon/AppIcon.icns ]; then cp assets/icon/AppIcon.icns "$APP/Contents/Resources/AppIcon.icns"; fi
mkdir -p "$APP/Contents/Resources/text" "$APP/Contents/Resources/characters"
if [ -f assets/text/briefing_fr.txt ]; then cp assets/text/briefing_fr.txt "$APP/Contents/Resources/text/"; fi
if ls design/characters/[0-9][0-9]-*.png >/dev/null 2>&1; then cp design/characters/[0-9][0-9]-*.png "$APP/Contents/Resources/characters/"; fi
if [ -d assets/planete ]; then mkdir -p "$APP/Contents/Resources/planete" && cp assets/planete/*.jpg assets/planete/LICENCE.txt "$APP/Contents/Resources/planete/"; fi
chmod +x "$APP/Contents/MacOS/Pong-3D"
echo "WIP prêt : $APP"
