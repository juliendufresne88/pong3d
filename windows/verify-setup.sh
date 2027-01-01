#!/bin/bash
# Verifie l'installeur Inno Setup : SHA-256, extraction, comparaison avec le stage.
# Ubuntu 24.04 fournit innoextract 1.9, qui refuse le loader Inno Setup 6.7.
# Passer INNOEXTRACT vers un binaire >= 1.11 (1.13 recommande).
set -euo pipefail
cd "$(dirname "$0")/.."

SETUP="windows/dist/Pong3D-Nibbles3D-Setup-1.0.0.exe"
STAGE="windows/dist/Pong3D-portable"
SUM="windows/dist/Pong3D-Nibbles3D-Setup-1.0.0.exe.sha256"
INNOEXTRACT="${INNOEXTRACT:-innoextract}"

if [ ! -f "$SETUP" ]; then
    echo "setup absent : $SETUP" >&2
    exit 1
fi
if [ ! -d "$STAGE" ]; then
    echo "stage absent : $STAGE" >&2
    exit 1
fi
# Avant l'extraction et avant « setup incomplet » : le refus de la DLL est distinct.
bash windows/refuse-sdk-dll.sh "$STAGE" "verify-setup.sh"
if [ ! -f "$SUM" ]; then
    echo "sha256 du setup absent : $SUM" >&2
    exit 1
fi
(cd windows/dist && sha256sum -c Pong3D-Nibbles3D-Setup-1.0.0.exe.sha256)

if ! command -v "$INNOEXTRACT" >/dev/null 2>&1 && [ ! -x "$INNOEXTRACT" ]; then
    echo "innoextract introuvable : $INNOEXTRACT" >&2
    exit 1
fi

OUT="$(mktemp -d)"
trap 'rm -rf "$OUT"' EXIT
"$INNOEXTRACT" -d "$OUT" -s "$SETUP" >/tmp/pong3d-innoextract.log
APP="$OUT/app"
if [ ! -d "$APP" ]; then
    echo "extraction innoextract sans dossier app" >&2
    cat /tmp/pong3d-innoextract.log >&2 || true
    exit 1
fi
bash windows/refuse-sdk-dll.sh "$APP" "verify-setup.sh"
if "$INNOEXTRACT" -l "$SETUP" | grep -iE 'pong3d_core\.dll|libpong3d_core' >/dev/null; then
    echo "REFUS pong3d_core.dll : verify-setup.sh" >&2
    exit 1
fi

python3 - "$STAGE" "$APP" << 'PY'
import hashlib
import sys
from pathlib import Path

stage = Path(sys.argv[1])
app = Path(sys.argv[2])

def files(root: Path):
    out = {}
    for path in root.rglob("*"):
        if path.is_file():
            rel = path.relative_to(root).as_posix()
            out[rel] = path
    return out

def digest(path: Path) -> str:
    h = hashlib.sha256()
    with path.open("rb") as fh:
        for chunk in iter(lambda: fh.read(1024 * 1024), b""):
            h.update(chunk)
    return h.hexdigest()

stage_files = files(stage)
app_files = files(app)

if any(name.endswith("installer.bat") or name == "installer.bat" for name in list(stage_files) + list(app_files)):
    raise SystemExit("installer.bat present dans le stage ou le setup")

missing = sorted(set(stage_files) - set(app_files))
extra = sorted(set(app_files) - set(stage_files))
if missing:
    raise SystemExit("setup incomplet, fichiers du stage absents : " + ", ".join(missing[:20]))
if extra:
    raise SystemExit("setup contient des fichiers hors stage : " + ", ".join(extra[:20]))

mismatch = []
for rel, src in sorted(stage_files.items()):
    if digest(src) != digest(app_files[rel]):
        mismatch.append(rel)
if mismatch:
    raise SystemExit("SHA-256 different entre stage et setup : " + ", ".join(mismatch[:20]))

wavs = [rel for rel in stage_files if rel.startswith("assets/audio/") and rel.endswith(".wav")]
if len(wavs) != 22:
    raise SystemExit(f"audio inattendu dans le setup : {len(wavs)} WAV (attendu 22)")

print(f"Setup verifie : {len(stage_files)} fichiers identiques au stage, {len(wavs)} WAV, installer.bat absent")
PY
