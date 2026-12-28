#!/bin/bash
# Vérifie macos/pack-mac.sh avec un faux bundle, sans toucher à un vrai .app.
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
SCRIPT="$ROOT/macos/pack-mac.sh"
WORKDIR="$(mktemp -d "${TMPDIR:-/tmp}/pong3d-pack-test.XXXXXX")"
trap 'rm -rf "$WORKDIR"' EXIT

fail() {
    printf 'échec : %s\n' "$*" >&2
    exit 1
}

bash -n "$SCRIPT"

# Sans application : échec propre, aucun dossier dist du dépôt requis.
if PONG3D_DIST="$WORKDIR/dist-missing" bash "$SCRIPT" "$WORKDIR/absent.app" >"$WORKDIR/missing.out" 2>"$WORKDIR/missing.err"; then
    fail "le script aurait dû refuser une application absente"
fi
grep -q "introuvable" "$WORKDIR/missing.err" || fail "message d'absence manquant"

APP="$WORKDIR/Pong 3D.app"
mkdir -p "$APP/Contents/MacOS" "$APP/Contents/Resources/text"
cat > "$APP/Contents/Info.plist" <<'EOF'
<?xml version="1.0" encoding="UTF-8"?>
<!DOCTYPE plist PUBLIC "-//Apple//DTD PLIST 1.0//EN" "http://www.apple.com/DTDs/PropertyList-1.0.dtd">
<plist version="1.0">
<dict>
    <key>CFBundleShortVersionString</key>
    <string>0.1</string>
    <key>CFBundleVersion</key>
    <string>1</string>
    <key>CFBundleName</key>
    <string>Pong 3D</string>
</dict>
</plist>
EOF
printf '#!/bin/sh\nexit 0\n' > "$APP/Contents/MacOS/Pong-3D"
chmod +x "$APP/Contents/MacOS/Pong-3D"
printf 'histoires factices\n' > "$APP/Contents/Resources/text/stories.json"
mkdir -p "$APP/Contents/Resources/audio/sfx/pong3d"
printf 'manifeste factice\n' > "$APP/Contents/Resources/audio/manifest.txt"
printf 'wav factice\n' > "$APP/Contents/Resources/audio/sfx/pong3d/frappe_raquette.wav"

DIST="$WORKDIR/dist"
PONG3D_DIST="$DIST" bash "$SCRIPT" "$APP"
ZIP="$DIST/Pong-3D-0.1-mac.zip"
[ -f "$ZIP" ] || fail "zip absent après le premier paquet"
[ -d "$APP" ] || fail "le faux .app source a disparu"
unzip -l "$ZIP" | grep -q "Pong 3D.app/Contents/MacOS/Pong-3D" || fail "le zip ne contient pas le binaire"
unzip -l "$ZIP" | grep -q "LISEZMOI.txt" || fail "le zip ne contient pas LISEZMOI.txt"
unzip -p "$ZIP" LISEZMOI.txt | grep -q "Krackhead Productions" || fail "marque absente du lisez-moi"

# Deuxième passage : l'ancien zip doit être archivé, pas effacé.
PONG3D_DIST="$DIST" bash "$SCRIPT" "$APP"
[ -f "$ZIP" ] || fail "zip absent après le second paquet"
archived="$(find "$DIST/.precedents" -name 'Pong-3D-0.1-mac.zip*' | wc -l | tr -d ' ')"
[ "$archived" -ge 1 ] || fail "le zip précédent n'a pas été archivé dans .precedents"
[ -d "$APP/Contents/MacOS" ] || fail "le faux .app a été modifié de façon destructive"

printf 'pack-mac : OK (%s)\n' "$DIST"
