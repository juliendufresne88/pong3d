#!/bin/bash
# Paquet Windows distribuable : compile Release, verifie le PE, copie les
# assets presents, produit une archive portable .zip et son .sha256.
# N'ecrit que sous windows/dist/. Ne modifie pas le client D3D11.
#
# Usage (racine du depot) :
#   bash windows/pack-windows.sh
# Variables :
#   PG_SKIP_BUILD=1   reutilise windows/build/bin/Pong3D.exe s'il existe
#   PG_SKIP_INNO=1    n'essaie pas de compiler l'installeur Inno Setup
set -euo pipefail

ROOT="$(cd "$(dirname "$0")/.." && pwd)"
cd "$ROOT"

need() {
    if ! command -v "$1" >/dev/null 2>&1; then
        echo "Outil manquant : $1" >&2
        exit 1
    fi
}

need python3
need zip
need x86_64-w64-mingw32-objdump
need sha256sum

SHA="$(git rev-parse --short=12 HEAD 2>/dev/null || echo dev)"
VER="1.0.0-windows+${SHA}"
EXE="windows/build/bin/Pong3D.exe"
STAGE="windows/dist/Pong3D-portable"
DIST="windows/dist"
ZIP_NAME="Pong3D-Nibbles3D-portable-${VER}.zip"
OBJDUMP="x86_64-w64-mingw32-objdump"

if [ "${PG_SKIP_BUILD:-0}" != "1" ]; then
    if [ -f windows/build.sh ]; then
        bash windows/build.sh
    else
        echo "windows/build.sh absent : compilation CMake MinGW de secours" >&2
        need cmake
        need x86_64-w64-mingw32-gcc
        need x86_64-w64-mingw32-g++
        cmake -S windows -B windows/build \
            -DCMAKE_BUILD_TYPE=Release \
            -DCMAKE_SYSTEM_NAME=Windows \
            -DCMAKE_SYSTEM_PROCESSOR=AMD64 \
            -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
            -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
            -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres \
            -DCMAKE_FIND_ROOT_PATH=/usr/x86_64-w64-mingw32 \
            -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
            -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
            -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY
        cmake --build windows/build --parallel "${NPROC:-$(nproc)}"
    fi
fi

if [ ! -f "$EXE" ]; then
    echo "Binaire introuvable : $EXE" >&2
    exit 1
fi

rm -rf "$STAGE"
mkdir -p "$STAGE/assets"
cp "$EXE" "$STAGE/Pong3D.exe"

python3 - "$EXE" "$STAGE" "$OBJDUMP" << 'PY'
import os
import shutil
import subprocess
import sys
from pathlib import Path

exe = Path(sys.argv[1])
stage = Path(sys.argv[2])
objdump = sys.argv[3]

data = exe.read_bytes()
if data[:2] != b"MZ":
    raise SystemExit("PE invalide : signature MZ absente")
pe_off = int.from_bytes(data[0x3C:0x40], "little")
if data[pe_off:pe_off + 4] != b"PE\0\0":
    raise SystemExit("PE invalide : signature PE absente")
machine = int.from_bytes(data[pe_off + 4:pe_off + 6], "little")
magic = int.from_bytes(data[pe_off + 24:pe_off + 26], "little")
if machine != 0x8664:
    raise SystemExit("PE : machine attendue AMD64 (0x8664), obtenu 0x%04x" % machine)
if magic != 0x20B:
    raise SystemExit("PE : en-tete PE32+ attendu (0x20B), obtenu 0x%04x" % magic)

dump = subprocess.check_output([objdump, "-p", str(exe)], text=True, errors="replace")
imports = []
for line in dump.splitlines():
    line = line.strip()
    if line.startswith("DLL Name:"):
        imports.append(line.split(":", 1)[1].strip())

if not imports:
    raise SystemExit("objdump n'a lu aucun import PE")

print("PE32+ AMD64 OK")
print("Imports PE :")
for name in imports:
    print("  ", name)

system = {
    "kernel32.dll", "user32.dll", "gdi32.dll", "d3d11.dll", "d3dcompiler_47.dll",
    "ole32.dll", "msvcrt.dll", "winmm.dll", "advapi32.dll", "shell32.dll",
    "dxgi.dll", "oleaut32.dll", "uuid.dll", "ntdll.dll", "ws2_32.dll",
    "windowscodecs.dll", "xaudio2_9.dll", "xaudio2_8.dll", "xinput1_4.dll",
    "xinput1_3.dll", "xinput9_1_0.dll", "winhttp.dll", "bcrypt.dll",
    "crypt32.dll", "setupapi.dll", "cfgmgr32.dll", "shlwapi.dll",
    "comdlg32.dll", "comctl32.dll", "imm32.dll", "version.dll", "uxtheme.dll",
    "dwmapi.dll", "hid.dll", "rpcrt4.dll", "sechost.dll", "bcryptprimitives.dll",
    "normaliz.dll", "wldap32.dll", "iphlpapi.dll", "dnsapi.dll", "nsi.dll",
    "powrprof.dll", "winspool.drv", "oleacc.dll", "usp10.dll", "gdiplus.dll",
}

mingw_runtime = {
    "libgcc_s_seh-1.dll", "libgcc_s_sjlj-1.dll", "libgcc_s_dw2-1.dll",
    "libstdc++-6.dll", "libwinpthread-1.dll", "libssp-0.dll",
    "libatomic-1.dll", "libgomp-1.dll", "libquadmath-0.dll",
    "libobjc-4.dll", "libgfortran-5.dll",
}

search_roots = []
for cmd in ("x86_64-w64-mingw32-g++", "x86_64-w64-mingw32-gcc"):
    try:
        libdir = subprocess.check_output([cmd, "-print-libgcc-file-name"], text=True).strip()
        if libdir:
            search_roots.append(Path(libdir).resolve().parent)
    except (subprocess.CalledProcessError, FileNotFoundError):
        pass
search_roots.extend([
    Path("/usr/lib/gcc/x86_64-w64-mingw32/13-win32"),
    Path("/usr/lib/gcc/x86_64-w64-mingw32/13-posix"),
    Path("/usr/x86_64-w64-mingw32/bin"),
    Path("/usr/x86_64-w64-mingw32/lib"),
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/bin"),
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/x86_64-w64-mingw32/lib"),
])

def find_mingw_dll(name: str):
    want = name.lower()
    for root in search_roots:
        if not root.is_dir():
            continue
        cand = root / name
        if cand.is_file():
            return cand
        try:
            for p in root.iterdir():
                if p.is_file() and p.name.lower() == want:
                    return p
        except OSError:
            continue
    return None

copied = []
missing = []
unknown = []
for name in imports:
    low = name.lower()
    if low in system or low.startswith("api-ms-") or low.startswith("ext-ms-"):
        continue
    found = find_mingw_dll(name)
    if found:
        dest = stage / found.name
        shutil.copy2(found, dest)
        copied.append(found.name)
        print("DLL MinGW copiee :", found.name)
        continue
    if low in mingw_runtime:
        missing.append(name)
    else:
        unknown.append(name)

if missing:
    raise SystemExit("DLL MinGW introuvable : " + ", ".join(missing))
if unknown:
    raise SystemExit("Import PE non systeme et introuvable dans MinGW : " + ", ".join(unknown))

# Relire les imports et exiger que chaque DLL non systeme soit dans le stage.
staged = {p.name.lower() for p in stage.iterdir() if p.is_file()}
still_missing = []
for name in imports:
    low = name.lower()
    if low in system or low.startswith("api-ms-") or low.startswith("ext-ms-"):
        continue
    if low not in staged:
        still_missing.append(name)
if still_missing:
    raise SystemExit("DLL absente du paquet apres copie : " + ", ".join(still_missing))

def link_state(dll_name, label):
    imported = any(n.lower() == dll_name for n in imports)
    if imported:
        print("Lien %s : dynamique (%s embarquee)" % (label, dll_name))
    else:
        print("Lien %s : statique (pas d'import %s)" % (label, dll_name))

link_state("libgcc_s_seh-1.dll", "libgcc")
link_state("libstdc++-6.dll", "libstdc++")
link_state("libwinpthread-1.dll", "winpthread")

report = stage / "PE-IMPORTS.txt"
with report.open("w", encoding="utf-8") as fh:
    fh.write("Pong3D.exe — imports PE (objdump)\n")
    fh.write("machine=AMD64 magic=PE32+\n")
    for name in imports:
        fh.write(name + "\n")
    fh.write("dll_mingw_copiees=" + (",".join(copied) if copied else "(aucune)") + "\n")
print("Rapport :", report)
PY

if [ -f windows/app.manifest ]; then
    cp windows/app.manifest "$STAGE/Pong3D.exe.manifest"
fi

if [ -f windows/pong3d.ico ]; then
    cp windows/pong3d.ico "$STAGE/pong3d.ico"
fi

printf '%s\n' "$VER" > "$STAGE/VERSION.txt"
printf '%s\n' "Krackhead Productions" >> "$STAGE/VERSION.txt"
printf '%s\n' "Pong 3D + Nibbles 3D" >> "$STAGE/VERSION.txt"

if [ -f windows/INSTALLER-README.md ]; then
    cp windows/INSTALLER-README.md "$STAGE/LISEZMOI.md"
fi
if [ -f LICENCES.md ]; then
    cp LICENCES.md "$STAGE/LICENCES.md"
fi
if [ -f assets/LICENCES-textures.txt ]; then
    mkdir -p "$STAGE/assets"
    cp assets/LICENCES-textures.txt "$STAGE/assets/LICENCES-textures.txt"
fi

copy_asset_dir() {
    local src="$1"
    local dest="$2"
    if [ -d "$src" ]; then
        mkdir -p "$(dirname "$dest")"
        cp -R "$src" "$dest"
        echo "Assets copies : $src"
    else
        echo "Assets absents (ignore) : $src"
    fi
}

copy_asset_dir assets/textures-cc0 "$STAGE/assets/textures-cc0"
copy_asset_dir assets/hdri-cc0 "$STAGE/assets/hdri-cc0"
copy_asset_dir assets/fonts "$STAGE/assets/fonts"
copy_asset_dir assets/drinks "$STAGE/assets/drinks"
copy_asset_dir assets/planete "$STAGE/assets/planete"
copy_asset_dir assets/icon "$STAGE/assets/icon"

cat > "$STAGE/assets/LISEZMOI.txt" << 'EOF'
Dossier assets du paquet Windows.
Le client cherche les textures et HDRI a cote de Pong3D.exe
(assets\textures-cc0 et assets\hdri-cc0). Si un fichier manque,
le rendu continue avec un repli procedural.
EOF

mkdir -p "$DIST"
rm -f "$DIST/$ZIP_NAME" "$DIST/$ZIP_NAME.sha256"
(
    cd "$DIST"
    zip -r -q "$ZIP_NAME" Pong3D-portable
    sha256sum "$ZIP_NAME" > "$ZIP_NAME.sha256"
)

echo "Archive : $ROOT/$DIST/$ZIP_NAME"
echo "SHA256  : $ROOT/$DIST/$ZIP_NAME.sha256"
cat "$DIST/$ZIP_NAME.sha256"

if [ "${PG_SKIP_INNO:-0}" != "1" ]; then
    ISCC_BIN=""
    if command -v iscc >/dev/null 2>&1; then
        ISCC_BIN="iscc"
    elif command -v ISCC >/dev/null 2>&1; then
        ISCC_BIN="ISCC"
    elif command -v ISCC.exe >/dev/null 2>&1; then
        ISCC_BIN="ISCC.exe"
    fi
    if [ -n "$ISCC_BIN" ]; then
        echo "Compilation Inno Setup avec $ISCC_BIN"
        "$ISCC_BIN" windows/installer.iss
    else
        echo "Inno Setup (ISCC) absent : installeur .exe non compile. Le script windows/installer.iss est pret."
    fi
fi
