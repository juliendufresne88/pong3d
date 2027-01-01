#!/bin/bash
# Lance l'exe sous Wine (xvfb + rendu logiciel) et verifie une capture non noire.
set -euo pipefail
cd "$(dirname "$0")/.."

EXE="windows/dist/Pong3D/Pong3D.exe"
if [ ! -f "$EXE" ]; then
    echo "Paquet absent. Lancement de windows/package.sh"
    bash windows/package.sh
fi
EXE="$(readlink -f "$EXE")"
bash windows/refuse-sdk-dll.sh "$(dirname "$EXE")" "smoke"
OUT="${PG_SMOKE_DIR:-/tmp/pong3d-smoke}"
rm -rf "$OUT"
mkdir -p "$OUT"

export WINEPREFIX="${WINEPREFIX:-/tmp/pong3d-wine}"
export WINEDEBUG="${WINEDEBUG:--all}"
export LIBGL_ALWAYS_SOFTWARE="${LIBGL_ALWAYS_SOFTWARE:-1}"
export GALLIUM_DRIVER="${GALLIUM_DRIVER:-llvmpipe}"
mkdir -p "$WINEPREFIX"
wineboot -u >/dev/null 2>&1 || true
# D3D11 via OpenGL (wined3d). Vulkan n'est pas garanti sur un runner.
wine reg add 'HKCU\Software\Wine\Direct3D' /v renderer /t REG_SZ /d gl /f >/dev/null 2>&1 || true
if command -v sudo >/dev/null 2>&1; then
    sudo apt-get install -y libvkd3d-shader1 mesa-vulkan-drivers >/dev/null 2>&1 || true
fi
lvp="$(ls /usr/share/vulkan/icd.d/*lvp* 2>/dev/null | head -1 || true)"
if [ -n "$lvp" ]; then export VK_ICD_FILENAMES="$lvp"; fi

x86_64-w64-mingw32-g++ -std=c++17 -Wall -Wextra -Werror -static -o "$OUT/test_atomic_save.exe" windows/tests/test_atomic_save.cpp
timeout 60 xvfb-run -a wine "$OUT/test_atomic_save.exe"
bash windows/test-pads.sh "$OUT"

WINSHOT='Z:\tmp\pong3d-smoke\shot.bmp'
if [ "$OUT" != "/tmp/pong3d-smoke" ]; then
    echo "PG_SMOKE_DIR doit rester /tmp/pong3d-smoke pour le chemin Wine Z:" >&2
    exit 1
fi

# Wine 10 sur un runner sans ecran : Xvfb explicite, puis un bureau virtuel.
# CreateWindow echoue si le processus n'a pas de DISPLAY utilisable.
WINEXE="Z:${EXE}"
WINEXE="${WINEXE//\//\\}"
set +e
# Lancement direct (pas explorer /desktop) : le bureau virtuel Wine n'a pas de
# contexte OpenGL, et D3D11CreateDeviceAndSwapChain echoue alors.
timeout 180 xvfb-run -a -s "-screen 0 1400x900x24 +extension GLX +render -noreset" \
    bash -c 'echo "DISPLAY=$DISPLAY"; xdpyinfo >/dev/null && echo "xdpyinfo ok" || echo "xdpyinfo echec"; glxinfo -B 2>&1 | head -15 || true; exec wine "$1" --screenshot "$2" --novsync --noaudio' \
    bash "$EXE" "$WINSHOT" \
    >"$OUT/wine.log" 2>&1
code=$?
set -e
echo "wine exit $code"
if [ -f "$OUT/wine.log" ]; then
    echo "---- wine.log ----"
    cat "$OUT/wine.log"
fi
if [ -f "$OUT/pong3d.log" ]; then
    echo "---- pong3d.log ----"
    cat "$OUT/pong3d.log"
fi
if [ ! -f "$OUT/shot.bmp" ]; then
    echo "capture absente : $OUT/shot.bmp" >&2
    exit 1
fi
test -f "$OUT/shot.bmp.txt"
cat "$OUT/shot.bmp.txt"

python3 - "$OUT/shot.bmp" "$OUT/shot.bmp.txt" << 'PY'
import struct, sys
bmp, status = sys.argv[1], sys.argv[2]
text = open(status, encoding="utf-8", errors="replace").read()
phase = None
bright = None
for line in text.splitlines():
    if line.startswith("phase="):
        phase = int(line.split("=", 1)[1])
    if line.startswith("bright="):
        bright = int(line.split("=", 1)[1])
data = open(bmp, "rb").read()
assert data[:2] == b"BM", "pas un BMP"
off = struct.unpack_from("<I", data, 10)[0]
w, h = struct.unpack_from("<ii", data, 18)
bits = struct.unpack_from("<H", data, 28)[0]
assert bits == 24, bits
row = (abs(w) * 3 + 3) & ~3
colorful = samples = 0
hh, ww = abs(h), abs(w)
for y in range(0, hh, 4):
    srcy = hh - 1 - y
    base = off + srcy * row
    for x in range(0, ww, 4):
        b, g, r = data[base + x * 3 : base + x * 3 + 3]
        samples += 1
        if abs(r - g) > 28 or abs(g - b) > 28 or abs(r - b) > 28:
            colorful += 1
print(f"bmp {ww}x{hh} colorful {colorful}/{samples} phase {phase} bright {bright}")
if phase != 2:
    sys.exit("la demo n'est pas arrivee en jeu (phase %s)" % phase)
if bright is None or bright < 1000:
    sys.exit("image trop sombre")
if colorful < 200:
    sys.exit("pas assez de couleur pour une arene")
print("smoke ok")
PY

if [ -n "${PG_SMOKE_PNG:-}" ]; then
    python3 - "$OUT/shot.bmp" "$OUT/shot-menu.bmp" "$PG_SMOKE_PNG" << 'PY'
import struct, sys, zlib
from pathlib import Path
def to_png(src, dst):
    data = Path(src).read_bytes()
    off = struct.unpack_from("<I", data, 10)[0]
    w, h = struct.unpack_from("<ii", data, 18)
    w, h = abs(w), abs(h)
    row = (w * 3 + 3) & ~3
    raw = []
    for y in range(h):
        srcy = h - 1 - y
        s = data[off + srcy * row : off + srcy * row + w * 3]
        rgb = bytearray(w * 3)
        for x in range(w):
            rgb[x * 3] = s[x * 3 + 2]
            rgb[x * 3 + 1] = s[x * 3 + 1]
            rgb[x * 3 + 2] = s[x * 3]
        raw.append(b"\x00" + bytes(rgb))
    def chunk(tag, payload):
        return struct.pack(">I", len(payload)) + tag + payload + struct.pack(">I", zlib.crc32(tag + payload) & 0xFFFFFFFF)
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 2, 0, 0, 0)
    png = b"\x89PNG\r\n\x1a\n" + chunk(b"IHDR", ihdr) + chunk(b"IDAT", zlib.compress(b"".join(raw), 6)) + chunk(b"IEND", b"")
    Path(dst).write_bytes(png)
play, menu, dest = sys.argv[1:]
to_png(play, dest)
menu_out = str(Path(dest).with_name("pong3d-wine-menu.png"))
if Path(menu).is_file():
    to_png(menu, menu_out)
    print(menu_out)
print(dest)
PY
fi

mkdir -p windows/dist/smoke
cp "$OUT/shot.bmp" "$OUT/shot.bmp.txt" windows/dist/smoke/
if [ -f "$OUT/shot-menu.bmp" ]; then cp "$OUT/shot-menu.bmp" windows/dist/smoke/; fi
echo "Capture : $OUT/shot.bmp"
# L'image et la phase sont le critere. wine explorer peut rendre un code non nul
# apres un jeu qui s'est termine correctement.
if [ "$code" -ne 0 ]; then
    echo "wine a rendu $code ; la capture est valide" >&2
fi
