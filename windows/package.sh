#!/bin/bash
# Produit windows/dist/Pong3D-<version>.zip : exe, DLL MinGW, texte d'installation.
set -euo pipefail
cd "$(dirname "$0")/.."
bash windows/build.sh

SHA="$(git rev-parse --short=12 HEAD 2>/dev/null || echo dev)"
VER="1.0.0-windows+${SHA}"
STAGE="windows/dist/Pong3D"
rm -rf "$STAGE"
mkdir -p "$STAGE/assets"
cp windows/build/bin/Pong3D.exe "$STAGE/Pong3D.exe"

python3 - << 'PY'
import shutil
from pathlib import Path
import subprocess
exe = Path("windows/build/bin/Pong3D.exe")
out = subprocess.check_output(["x86_64-w64-mingw32-objdump", "-p", str(exe)], text=True, errors="replace")
system = {
    "kernel32.dll", "user32.dll", "gdi32.dll", "d3d11.dll", "d3dcompiler_47.dll",
    "ole32.dll", "msvcrt.dll", "winmm.dll", "advapi32.dll", "shell32.dll",
    "dxgi.dll", "oleaut32.dll", "uuid.dll", "ntdll.dll", "ws2_32.dll",
    "winhttp.dll",
}
roots = [
    Path("/usr/lib/gcc/x86_64-w64-mingw32/13-win32"),
    Path("/usr/lib/gcc/x86_64-w64-mingw32/13-posix"),
    Path("/usr/x86_64-w64-mingw32/bin"),
    Path("/usr/x86_64-w64-mingw32/lib"),
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/bin"),
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/lib"),
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/lib/gcc/x86_64-w64-mingw32/14.0.0"),
]
stage = Path("windows/dist/Pong3D")
for line in out.splitlines():
    line = line.strip()
    if not line.startswith("DLL Name:"):
        continue
    name = line.split(":", 1)[1].strip()
    # Pong3D.exe reste lié en statique : pong3d_core.dll est un SDK séparé,
    # hors zip et hors installeur.
    if name.lower() == "pong3d_core.dll":
        continue
    if name.lower() in system or name.lower().startswith("api-ms-"):
        continue
    found = None
    for root in roots:
        cand = root / name
        if cand.is_file():
            found = cand
            break
        if root.is_dir():
            for p in root.iterdir():
                if p.name.lower() == name.lower() and p.is_file():
                    found = p
                    break
        if found:
            break
    if not found:
        raise SystemExit("DLL introuvable pour le paquet : " + name)
    shutil.copy2(found, stage / found.name)
    print("DLL", found.name)
PY

if [ -e "$STAGE/pong3d_core.dll" ]; then
    echo "paquet refusé : pong3d_core.dll ne doit pas entrer dans le zip tant que Pong3D.exe est lié en statique" >&2
    exit 1
fi

printf '%s\n' "$VER" > "$STAGE/VERSION.txt"
cp windows/README.md "$STAGE/LISEZMOI.md"
cp windows/install.bat "$STAGE/installer.bat"
if [ -f LICENCES.md ]; then cp LICENCES.md "$STAGE/LICENCES.md"; fi
if [ -d assets/textures-cc0 ]; then cp -R assets/textures-cc0 "$STAGE/assets/textures-cc0"; fi
if [ -d assets/hdri-cc0 ]; then cp -R assets/hdri-cc0 "$STAGE/assets/hdri-cc0"; fi
if [ -d assets/fonts ]; then cp -R assets/fonts "$STAGE/assets/fonts"; fi
if [ -d assets/planete ]; then cp -R assets/planete "$STAGE/assets/planete"; fi
if [ -d assets/drinks ]; then cp -R assets/drinks "$STAGE/assets/drinks"; fi
if [ -d assets/audio ]; then cp -R assets/audio "$STAGE/assets/audio"; fi
need_asset() {
    if [ ! -e "$1" ]; then
        printf 'paquet incomplet : %s\n' "$1" >&2
        exit 1
    fi
}
need_asset "$STAGE/assets/fonts/Audiowide-Regular.ttf"
need_asset "$STAGE/assets/fonts/Exo2.ttf"
need_asset "$STAGE/assets/fonts/OFL-Audiowide.txt"
need_asset "$STAGE/assets/fonts/OFL-Exo2.txt"
need_asset "$STAGE/assets/planete/terre-2048.jpg"
need_asset "$STAGE/assets/planete/terre-3840.jpg"
need_asset "$STAGE/assets/planete/lumieres-nuit-2048.jpg"
need_asset "$STAGE/assets/drinks/label-gatorade.png"
need_asset "$STAGE/assets/drinks/label-sport.png"
need_asset "$STAGE/assets/hdri-cc0/hdri-stade/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-cirque/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-lutte/latlong.jpg"
need_asset "$STAGE/assets/hdri-cc0/hdri-orlando/latlong.jpg"
need_asset "$STAGE/assets/textures-cc0/parquet-gymnase/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/asphalte-piste/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/piste-bleue/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/caoutchouc-gym/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/acier-brosse/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/acier-brosse-argent/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/alu-brosse/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/verre-nuit/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/onyx/albedo.jpg"
need_asset "$STAGE/assets/textures-cc0/facade-verre/albedo.jpg"
need_asset "$STAGE/assets/audio/manifest.txt"
need_asset "$STAGE/assets/audio/sfx/manifest_sfx.json"
need_asset "$STAGE/assets/audio/sfx/pong3d/frappe_raquette.wav"
need_asset "$STAGE/assets/audio/sfx/commun/menu_selection.wav"
need_asset "$STAGE/assets/audio/sfx/nibbles3d/pomme_collecte.wav"
cat > "$STAGE/assets/LISEZMOI.txt" << 'EOF'
Cette version Windows dessine l'arene, les raquettes, la balle, le score
et les menus a partir du coeur C partage. Le son de base est synthetise
(XAudio2). Les fichiers WAV et MP3 du manifeste assets/audio sont charges
s'ils sont presents : voix et effets ElevenLabs, memes noms que sur Mac.

Le client charge les 10 materiaux CC0 du pack PBR (parquet-gymnase,
asphalte-piste, piste-bleue, caoutchouc-gym, acier-brosse,
acier-brosse-argent, alu-brosse, verre-nuit, onyx, facade-verre) et les
4 HDRI (hdri-stade, hdri-cirque, hdri-lutte, hdri-orlando) depuis ce
dossier assets, a cote de Pong3D.exe. Si un fichier manque, le rendu
retombe sur les couleurs unies du coeur.

Ce paquet embarque aussi les polices OFL Audiowide et Exo 2, les textures
de la planete (terre et lumieres de nuit) et les deux etiquettes de
boissons de la foule (assets/drinks).
EOF

mkdir -p windows/dist
(
    cd windows/dist
    rm -f "Pong3D-${VER}.zip"
    zip -r "Pong3D-${VER}.zip" Pong3D
)
echo "Archive : $(pwd)/windows/dist/Pong3D-${VER}.zip"
