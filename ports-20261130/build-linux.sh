#!/bin/sh
# Linux x86_64 : binaire distribuable (SDL2 statique, glibc 2.34+).
# SDL2_DIR doit pointer vers une SDL2 statique (voir README, « Recompiler »).
set -e
cd "$(dirname "$0")"
cmake -S . -B build-linux -DCMAKE_BUILD_TYPE=Release -DPONG3D_SDL_STATIC=ON ${SDL2_DIR:+-DSDL2_DIR=$SDL2_DIR}
cmake --build build-linux -j
