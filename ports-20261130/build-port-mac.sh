#!/bin/sh
# Pong 3D — port SDL2/OpenGL : compilation de validation sur macOS (Apple Silicon ou Intel).
# Demande SDL2 (Homebrew : brew install sdl2). Ne touche à rien hors de ce dossier.
set -e
cd "$(dirname "$0")"
mkdir -p builds/macos-validation
SRCS="src/main.c $(for f in game scene paddles ball intro physics ai menu font math3d mesh audio settings world pad characters net ranking arenas briefing tournament noc crowd; do printf 'core-snapshot/src/%s.c ' $f; done)"
cc -std=c11 -O2 -Wall -Icore-snapshot/include -Isrc $(sdl2-config --cflags) $SRCS -o builds/macos-validation/pong3d-port $(sdl2-config --libs) -lm
echo "OK : builds/macos-validation/pong3d-port"
