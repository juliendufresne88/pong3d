#!/bin/bash
# Paquet Windows distribuable : compile Release, verifie le PE, copie
# l'exe, les DLL, les assets (via stage-assets.sh), le manifeste DPI et
# l'icone. N'embarque pas installer.bat. Produit une archive portable
# .zip, son .sha256, et tente l'installeur Inno Setup.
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
NIBBLES_EXE="windows/build/bin/Nibbles3D.exe"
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

# Nibbles 3D n'a pas d'exe Windows separe sur main : le meme Pong3D.exe
# lance Nibbles avec --game nibbles. Si un Nibbles3D.exe apparait, on l'embarque.
if [ -f "$NIBBLES_EXE" ]; then
    cp "$NIBBLES_EXE" "$STAGE/Nibbles3D.exe"
    echo "Nibbles3D.exe copie dans le paquet"
else
    echo "Pas de Nibbles3D.exe : Nibbles 3D se lance via Pong3D.exe --game nibbles"
fi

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
    Path("/opt/homebrew/opt/mingw-w64/toolchain-x86_64/lib/gcc/x86_64-w64-mingw32/14.0.0"),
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

# README client et licences. Le pack portable ne copie pas installer.bat :
# l'installation Windows passe par l'installeur Inno Setup.
if [ -f windows/README.md ]; then
    cp windows/README.md "$STAGE/LISEZMOI.md"
fi
if [ -f windows/INSTALLER-README.md ]; then
    cp windows/INSTALLER-README.md "$STAGE/INSTALLATEUR.md"
fi
if [ -f LICENCES.md ]; then
    cp LICENCES.md "$STAGE/LICENCES.md"
fi
# Copie + verification communes avec package.sh, dont assets/audio au complet
# a cote de l'exe (pg_audio_fs.c cherche {dossier_exe}/assets/audio).
bash windows/stage-assets.sh "$STAGE"

if [ -e "$STAGE/installer.bat" ]; then
    echo "pack portable : installer.bat ne doit pas etre present" >&2
    exit 1
fi

if [ -d assets/icon ]; then
    rm -rf "$STAGE/assets/icon"
    cp -R assets/icon "$STAGE/assets/icon"
    echo "Assets copies : assets/icon"
fi

cat > "$STAGE/Nibbles 3D.cmd" << 'EOF'
@echo off
rem Nibbles 3D n'a pas d'exe Windows separe : le client Pong 3D l'heberge.
if exist "%~dp0Nibbles3D.exe" (
  start "" "%~dp0Nibbles3D.exe"
) else (
  start "" "%~dp0Pong3D.exe" --game nibbles
)
EOF

# Contrôle du dossier final, après toutes les copies du stage, puis du zip.
if [ "${PG_TEST_PLANT_SDK_DLL:-0}" = "1" ]; then
    printf 'fake sdk dll\n' > "$STAGE/pong3d_core.dll"
fi
bash windows/refuse-sdk-dll.sh "$STAGE" "pack-windows.sh"

mkdir -p "$DIST"
rm -f "$DIST/$ZIP_NAME" "$DIST/$ZIP_NAME.sha256"
(
    cd "$DIST"
    zip -r -q "$ZIP_NAME" Pong3D-portable
    sha256sum "$ZIP_NAME" > "$ZIP_NAME.sha256"
    if unzip -l "$ZIP_NAME" | grep -F 'installer.bat' >/dev/null; then
        echo "pack portable : installer.bat present dans $ZIP_NAME" >&2
        exit 1
    fi
)
bash windows/refuse-sdk-dll.sh "$DIST/$ZIP_NAME" "pack-windows.sh"

echo "Archive : $ROOT/$DIST/$ZIP_NAME"
echo "SHA256  : $ROOT/$DIST/$ZIP_NAME.sha256"
cat "$DIST/$ZIP_NAME.sha256"

find_iscc() {
    if command -v iscc >/dev/null 2>&1; then
        command -v iscc
        return 0
    fi
    if command -v ISCC >/dev/null 2>&1; then
        command -v ISCC
        return 0
    fi
    if command -v ISCC.exe >/dev/null 2>&1; then
        command -v ISCC.exe
        return 0
    fi
    local wine_candidates=(
        "${WINEPREFIX:-$HOME/.wine}/drive_c/Program Files (x86)/Inno Setup 6/ISCC.exe"
        "${WINEPREFIX:-$HOME/.wine}/drive_c/Program Files/Inno Setup 6/ISCC.exe"
        "${WINEPREFIX:-$HOME/.wine}/drive_c/Program Files (x86)/Inno Setup 7/ISCC.exe"
        "${WINEPREFIX:-$HOME/.wine}/drive_c/Program Files/Inno Setup 7/ISCC.exe"
    )
    local cand
    for cand in "${wine_candidates[@]}"; do
        if [ -f "$cand" ]; then
            printf '%s\n' "$cand"
            return 0
        fi
    done
    return 1
}

if [ "${PG_SKIP_INNO:-0}" != "1" ]; then
    ISCC_BIN=""
    if ISCC_BIN="$(find_iscc)"; then
        echo "Compilation Inno Setup avec $ISCC_BIN"
        case "$ISCC_BIN" in
            *.exe|*.EXE)
                run_wine() {
                    if [ -z "${DISPLAY:-}" ] && command -v xvfb-run >/dev/null 2>&1; then
                        xvfb-run -a "$@"
                    else
                        "$@"
                    fi
                }
                if command -v wine >/dev/null 2>&1; then
                    run_wine wine "$ISCC_BIN" windows/installer.iss
                elif command -v wine64 >/dev/null 2>&1; then
                    run_wine wine64 "$ISCC_BIN" windows/installer.iss
                else
                    echo "ISCC.exe trouve mais Wine est absent : installeur .exe non compile." >&2
                    exit 1
                fi
                ;;
            *)
                "$ISCC_BIN" windows/installer.iss
                ;;
        esac
        SETUP="windows/dist/Pong3D-Nibbles3D-Setup-1.0.0.exe"
        if [ ! -f "$SETUP" ]; then
            echo "ISCC a termine sans produire $SETUP" >&2
            exit 1
        fi
        (cd windows/dist && sha256sum Pong3D-Nibbles3D-Setup-1.0.0.exe > Pong3D-Nibbles3D-Setup-1.0.0.exe.sha256)
        echo "SHA256 setup :"
        cat windows/dist/Pong3D-Nibbles3D-Setup-1.0.0.exe.sha256
    else
        echo "Inno Setup (ISCC) absent : installeur .exe non compile. Le script windows/installer.iss est pret."
        if [ "${PG_REQUIRE_INNO:-0}" = "1" ]; then
            echo "Inno Setup (ISCC) requis mais absent" >&2
            exit 1
        fi
    fi
fi
