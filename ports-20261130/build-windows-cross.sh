#!/bin/sh
# Windows x64 par compilation croisée mingw-w64 (depuis Linux).
# SDL2_MINGW : dossier x86_64-w64-mingw32 de SDL2-devel-2.30.9-mingw.tar.gz
set -e
cd "$(dirname "$0")"
: "${SDL2_MINGW:?définir SDL2_MINGW=/chemin/SDL2-2.30.9/x86_64-w64-mingw32}"
cmake -S . -B build-windows -DCMAKE_TOOLCHAIN_FILE=toolchain-mingw64.cmake -DSDL2_MINGW_ROOT="$SDL2_MINGW" -DSDL2_DIR="$SDL2_MINGW/lib/cmake/SDL2"
cmake --build build-windows -j
cp "$SDL2_MINGW/bin/SDL2.dll" build-windows/
