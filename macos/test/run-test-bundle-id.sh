#!/bin/bash
# Vérifie l'identifiant de paquet courant, sans lancer le jeu.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/../.." && pwd)"
fail() { printf 'échec : %s\n' "$*" >&2; exit 1; }

plist_id="$(/usr/libexec/PlistBuddy -c 'Print :CFBundleIdentifier' "$ROOT/macos/Info.plist")"
[ "$plist_id" = "ca.krackhead.pong3d" ] || fail "Info.plist : $plist_id"
grep -q 'identifier ca.krackhead.pong3d' "$ROOT/macos/build.sh" || fail "build.sh sans le nouvel identifiant"
grep -q 'ca.krackhead.pong3d.wip' "$ROOT/macos/build-wip.sh" || fail "build-wip.sh sans l'identifiant WIP"
if grep -n 'crackheads' "$ROOT/macos/Info.plist" "$ROOT/macos/build.sh" "$ROOT/macos/build-wip.sh"; then
    fail "ancien identifiant encore présent dans le paquet Mac"
fi
printf 'bundle id : OK (%s)\n' "$plist_id"
