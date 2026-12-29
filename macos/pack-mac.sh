#!/bin/bash
# Paquet Mac distribuable de Pong 3D — Krackhead Productions.
# Part d'une application déjà construite par macos/build.sh.
# Ne compile pas, ne modifie pas macos/build.sh, n'efface aucun paquet :
# tout zip ou dmg déjà présent dans le dossier de sortie est déplacé
# vers .precedents/ avant d'écrire le nouveau.
#
# Usage, depuis n'importe où :
#   bash macos/pack-mac.sh
#   bash macos/pack-mac.sh "/chemin/Pong 3D.app"
#
# Variables :
#   PONG3D_APP   application source (défaut : macos/Pong 3D.app)
#   PONG3D_DIST  dossier de sortie (défaut : macos/dist)
#
# Sortie : macos/dist/Pong-3D-<version>-mac.zip
#          macos/dist/Pong-3D-<version>-mac.dmg  (si hdiutil est disponible)
#
# Sur Linux le script reste exécutable : sans application Mac il s'arrête
# proprement. codesign --verify --deep --strict est lancé seulement si
# codesign est disponible.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"
APP="${1:-${PONG3D_APP:-$ROOT/macos/Pong 3D.app}}"
DIST="${PONG3D_DIST:-$ROOT/macos/dist}"
PRECEDENTS="$DIST/.precedents"
STUDIO="Krackhead Productions"

die() {
    printf '%s\n' "$*" >&2
    exit 1
}

have_cmd() {
    command -v "$1" >/dev/null 2>&1
}

plist_value() {
    local plist="$1" key="$2" raw=""
    if [ -x /usr/libexec/PlistBuddy ]; then
        raw="$(/usr/libexec/PlistBuddy -c "Print :$key" "$plist" 2>/dev/null || true)"
    elif have_cmd python3; then
        raw="$(python3 - "$plist" "$key" <<'PY'
import plistlib, sys
path, key = sys.argv[1], sys.argv[2]
with open(path, "rb") as fh:
    data = plistlib.load(fh)
val = data.get(key, "")
print("" if val is None else val)
PY
)"
    fi
    printf '%s' "$raw"
}

safe_token() {
    printf '%s' "$1" | tr -c 'A-Za-z0-9._-' '-'
}

archive_previous() {
    local item base dest stamp n
    mkdir -p "$PRECEDENTS"
    shopt -s nullglob
    for item in "$DIST"/*.zip "$DIST"/*.dmg "$DIST"/*.sha256; do
        [ -e "$item" ] || continue
        base="$(basename "$item")"
        dest="$PRECEDENTS/$base"
        if [ -e "$dest" ]; then
            stamp="$(date +%Y%m%d-%H%M%S)"
            n=0
            dest="$PRECEDENTS/${base}.${stamp}"
            while [ -e "$dest" ]; do
                n=$((n + 1))
                dest="$PRECEDENTS/${base}.${stamp}.${n}"
            done
        fi
        mv "$item" "$dest"
        printf 'Paquet précédent archivé : %s\n' "$dest"
    done
    shopt -u nullglob
}

verify_app() {
    local exe plist
    [ -d "$APP" ] || die "Application Mac introuvable : $APP
Construisez-la d'abord avec : bash macos/build.sh"
    case "$APP" in
        *.app) ;;
        *) die "Le chemin n'est pas un bundle .app : $APP" ;;
    esac
    plist="$APP/Contents/Info.plist"
    exe="$APP/Contents/MacOS/Pong-3D"
    [ -f "$plist" ] || die "Paquet incomplet : $plist"
    [ -f "$exe" ] || die "Paquet incomplet : $exe"
    [ -x "$exe" ] || die "Binaire non exécutable : $exe"
    if [ -d "$ROOT/assets/audio/sfx" ]; then
        [ -f "$APP/Contents/Resources/audio/sfx/pong3d/frappe_raquette.wav" ] \
            || die "Paquet incomplet : Contents/Resources/audio/sfx (SFX ponctuels)"
        [ -f "$APP/Contents/Resources/audio/manifest.txt" ] \
            || die "Paquet incomplet : Contents/Resources/audio/manifest.txt"
    fi
}

verify_signature() {
    if ! have_cmd codesign; then
        printf 'codesign absent : vérification de signature ignorée sur cette machine.\n'
        return 0
    fi
    codesign --verify --deep --strict "$APP"
    printf 'codesign --verify --deep --strict : OK\n'
}

write_zip() {
    local zip_path="$1" stage="$2"
    # ditto conserve les droits, les liens et les fourches de ressources du .app.
    if have_cmd ditto; then
        (
            cd "$stage"
            ditto -c -k --sequesterRsrc --keepParent "Pong 3D.app" "$zip_path"
            # Le lisez-moi voyage à côté de l'app, hors du bundle signé.
            if have_cmd zip; then
                zip -q "$zip_path" "LISEZMOI.txt"
            fi
        )
    elif have_cmd zip; then
        (
            cd "$stage"
            zip -r -y -q "$zip_path" "Pong 3D.app" "LISEZMOI.txt"
        )
    else
        die "Ni ditto ni zip : impossible de produire l'archive."
    fi
    [ -f "$zip_path" ] || die "Archive zip non produite : $zip_path"
}

write_dmg() {
    local dmg_path="$1" stage="$2"
    if ! have_cmd hdiutil; then
        printf 'hdiutil absent : image .dmg non produite (le zip suffit).\n'
        return 0
    fi
    # Pas de -ov : un dmg encore présent ici serait un oubli d'archivage.
    hdiutil create -volname "Pong 3D" -srcfolder "$stage" -format UDZO "$dmg_path"
    [ -f "$dmg_path" ] || die "Image disque non produite : $dmg_path"
}

write_checksum() {
    local file="$1"
    if have_cmd shasum; then
        (cd "$(dirname "$file")" && shasum -a 256 "$(basename "$file")" > "$(basename "$file").sha256")
    elif have_cmd sha256sum; then
        (cd "$(dirname "$file")" && sha256sum "$(basename "$file")" > "$(basename "$file").sha256")
    fi
}

main() {
    local version build sha stamp stage zip_name dmg_name zip_path dmg_path
    verify_app
    verify_signature

    version="$(plist_value "$APP/Contents/Info.plist" CFBundleShortVersionString)"
    build="$(plist_value "$APP/Contents/Info.plist" CFBundleVersion)"
    [ -n "$version" ] || version="0.1"
    [ -n "$build" ] || build="1"
    version="$(safe_token "$version")"
    build="$(safe_token "$build")"
    sha="$(git -C "$ROOT" rev-parse --short=12 HEAD 2>/dev/null || echo dev)"
    stamp="$(date +%Y%m%d)"

    mkdir -p "$DIST"
    DIST="$(cd "$DIST" && pwd)"
    PRECEDENTS="$DIST/.precedents"
    archive_previous

    stage="$(mktemp -d "${TMPDIR:-/tmp}/pong3d-pack.XXXXXX")"
    # Copie de travail seulement. L'application source n'est ni déplacée ni effacée.
    if have_cmd ditto; then
        ditto "$APP" "$stage/Pong 3D.app"
    else
        cp -R "$APP" "$stage/Pong 3D.app"
    fi

    cat > "$stage/LISEZMOI.txt" <<EOF
Pong 3D — ${STUDIO}
Version ${version} (${build}), ${stamp}, ${sha}

Ouvrez « Pong 3D.app ». Au premier lancement, acceptez le pare-feu
et l'accès au réseau local si macOS le demande.

Signature : ad hoc (pas de certificat Developer ID dans ce dépôt).
EOF

    zip_name="Pong-3D-${version}-mac.zip"
    dmg_name="Pong-3D-${version}-mac.dmg"
    zip_path="$DIST/$zip_name"
    dmg_path="$DIST/$dmg_name"

    write_zip "$zip_path" "$stage"
    write_checksum "$zip_path"
    write_dmg "$dmg_path" "$stage"
    if [ -f "$dmg_path" ]; then
        write_checksum "$dmg_path"
    fi

    # Le dossier temporaire de copie n'est pas un paquet livré.
    rm -rf "$stage"

    printf 'Paquet zip : %s\n' "$zip_path"
    if [ -f "$dmg_path" ]; then
        printf 'Paquet dmg : %s\n' "$dmg_path"
    fi
    printf '%s\n' "$STUDIO"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    main "$@"
fi
