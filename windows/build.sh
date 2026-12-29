#!/bin/bash
# Cross-compilation MinGW-w64 (Linux ou WSL) -> Pong3D.exe x64.
# Le meme CMake sert pour MSVC : voir windows/README.md.
set -euo pipefail
cd "$(dirname "$0")/.."

SHA="$(git rev-parse --short=12 HEAD 2>/dev/null || echo dev)"
VER="1.0.0-windows"
GEN="windows/build/generated"
mkdir -p "$GEN"
cat > "$GEN/version.gen.h" << EOF
#pragma once
#define PG_WIN_VERSION "${VER}"
#define PG_WIN_GIT "${SHA}"
#define PG_WIN_VERSION_FULL PG_WIN_VERSION "+" PG_WIN_GIT
EOF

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

cmake --build windows/build --parallel "${NPROC:-$(nproc)}" --target Pong3D pong3d_core pong3d_dll_smoke
# Les JPEG CC0 / HDRI / planète sont lus à côté de l'exe (repli : racine du dépôt).
BIN="windows/build/bin"
mkdir -p "$BIN/assets"
if [ -d assets/textures-cc0 ]; then cp -R assets/textures-cc0 "$BIN/assets/"; fi
if [ -d assets/hdri-cc0 ]; then cp -R assets/hdri-cc0 "$BIN/assets/"; fi
if [ -d assets/planete ]; then cp -R assets/planete "$BIN/assets/"; fi
if [ -d assets/audio ]; then cp -R assets/audio "$BIN/assets/"; fi
echo "Binaire : $(pwd)/windows/build/bin/Pong3D.exe"
echo "Version : ${VER}+${SHA}"
if [ ! -f windows/build/bin/pong3d_core.dll ]; then
    echo "Échec du build MinGW : pong3d_core.dll est absente de windows/build/bin." >&2
    exit 1
fi
if [ ! -f windows/build/bin/pong3d_dll_smoke.exe ]; then
    echo "Échec du build MinGW : pong3d_dll_smoke.exe est absent de windows/build/bin." >&2
    exit 1
fi
echo "DLL : $(pwd)/windows/build/bin/pong3d_core.dll"
echo "Smoke : $(pwd)/windows/build/bin/pong3d_dll_smoke.exe"
