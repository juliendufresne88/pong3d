#!/bin/bash
# Refuse pong3d_core.dll et libpong3d_core* dans un stage ou une archive.
# Pong3D.exe reste lié en statique : la bibliothèque partagée est un SDK séparé.
set -euo pipefail

TARGET="${1:-}"
LABEL="${2:-paquet}"

if [ -z "$TARGET" ]; then
    echo "Usage : bash windows/refuse-sdk-dll.sh <stage|zip> [libellé]" >&2
    exit 2
fi

found=""
if [ -d "$TARGET" ]; then
    found="$(find "$TARGET" \( -iname 'pong3d_core.dll' -o -iname 'libpong3d_core*' \) -print)"
elif [ -f "$TARGET" ]; then
    found="$(unzip -l "$TARGET" | grep -iE 'pong3d_core\.dll|libpong3d_core' || true)"
else
    echo "$LABEL : cible absente : $TARGET" >&2
    exit 1
fi

if [ -n "$found" ]; then
    echo "$LABEL refusé : pong3d_core.dll / libpong3d_core ne doit entrer ni dans le zip ni dans l'installeur tant que Pong3D.exe est lié en statique" >&2
    printf '%s\n' "$found" >&2
    exit 1
fi
