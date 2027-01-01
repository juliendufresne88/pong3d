#!/bin/bash
# Produit windows/dist/Pong3D-<version>.zip : exe, DLL MinGW, LISEZMOI.
# N'embarque pas installer.bat : aucun paquet publie ne doit le contenir.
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

printf '%s\n' "$VER" > "$STAGE/VERSION.txt"
cp windows/README.md "$STAGE/LISEZMOI.md"
if [ -f LICENCES.md ]; then cp LICENCES.md "$STAGE/LICENCES.md"; fi
# Copie + verification communes avec pack-windows.sh, dont assets/audio au complet.
bash windows/stage-assets.sh "$STAGE"

# Contrôle après le staging : stage-assets.sh et les copies précédentes sont terminés.
if [ "${PG_TEST_PLANT_SDK_DLL:-0}" = "1" ]; then
    printf 'fake sdk dll\n' > "$STAGE/pong3d_core.dll"
fi
bash windows/refuse-sdk-dll.sh "$STAGE" "package.sh"

if [ -e "$STAGE/installer.bat" ]; then
    echo "zip CI : installer.bat ne doit pas etre present" >&2
    exit 1
fi

mkdir -p windows/dist
(
    cd windows/dist
    rm -f "Pong3D-${VER}.zip"
    zip -r "Pong3D-${VER}.zip" Pong3D
    if unzip -l "Pong3D-${VER}.zip" | grep -F 'installer.bat' >/dev/null; then
        echo "zip CI : installer.bat present dans Pong3D-${VER}.zip" >&2
        exit 1
    fi
)
bash windows/refuse-sdk-dll.sh "windows/dist/Pong3D-${VER}.zip" "package.sh"
echo "Archive : $(pwd)/windows/dist/Pong3D-${VER}.zip"
