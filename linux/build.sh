#!/usr/bin/env bash
# Compile Pong 3D (et Nibbles 3D si les sources sont présentes) pour Linux x86_64.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LINUX="$ROOT/linux"
cd "$LINUX"

need() {
  if ! command -v "$1" >/dev/null 2>&1; then
    echo "Outil manquant : $1" >&2
    exit 1
  fi
}

need gcc
need make
need python3
if ! pkg-config --exists sdl2; then
  echo "SDL2 introuvable. Sur CachyOS : sudo pacman -S --needed sdl2-compat libglvnd" >&2
  echo "Pour compiler : sudo pacman -S --needed gcc make pkgconf sdl2-compat mesa libglvnd" >&2
  exit 1
fi

python3 "$LINUX/tools/make-icons.py"
make -C "$LINUX" pong3d -j"$(nproc 2>/dev/null || echo 2)"
if [[ -f "$LINUX/src/nibbles_main.c" ]]; then
  make -C "$LINUX" nibbles3d -j"$(nproc 2>/dev/null || echo 2)"
fi

mkdir -p "$LINUX/dist/pong3d" "$LINUX/dist/bureau"
install -m 0755 "$LINUX/build/pong3d" "$LINUX/dist/pong3d/pong3d"
install -m 0644 "$LINUX/icons/pong3d.png" "$LINUX/dist/pong3d/pong3d.png"
install -m 0644 "$ROOT/assets/fonts/Audiowide-Regular.ttf" "$LINUX/dist/pong3d/" 2>/dev/null || true
install -m 0644 "$ROOT/assets/fonts/Exo2.ttf" "$LINUX/dist/pong3d/" 2>/dev/null || true
install -m 0644 "$ROOT/assets/fonts/OFL-Audiowide.txt" "$LINUX/dist/pong3d/" 2>/dev/null || true
install -m 0644 "$ROOT/assets/fonts/OFL-Exo2.txt" "$LINUX/dist/pong3d/" 2>/dev/null || true
GIT="$(git -C "$ROOT" rev-parse --short HEAD 2>/dev/null || echo dev)"
printf '1.0.0-linux+%s\nKrackhead Productions\nPong 3D\n' "$GIT" > "$LINUX/dist/pong3d/VERSION.txt"

cat > "$LINUX/dist/bureau/Pong 3D.desktop" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=Pong 3D
Name[fr]=Pong 3D
Comment=Pong 3D — Krackhead Productions
Comment[fr]=Pong 3D — Krackhead Productions
Exec=$LINUX/dist/pong3d/pong3d
Icon=$LINUX/dist/pong3d/pong3d.png
Terminal=false
Categories=Game;ArcadeGame;
StartupNotify=true
StartupWMClass=Pong 3D — Krackhead Productions
EOF
chmod +x "$LINUX/dist/bureau/Pong 3D.desktop"

if [[ -x "$LINUX/build/nibbles3d" ]]; then
  mkdir -p "$LINUX/dist/nibbles3d"
  install -m 0755 "$LINUX/build/nibbles3d" "$LINUX/dist/nibbles3d/nibbles3d"
  install -m 0644 "$LINUX/icons/nibbles3d.png" "$LINUX/dist/nibbles3d/nibbles3d.png"
  printf '1.0.0-linux+%s\nKrackhead Productions\nNibbles 3D\n' "$GIT" > "$LINUX/dist/nibbles3d/VERSION.txt"
  cat > "$LINUX/dist/bureau/Nibbles 3D.desktop" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=Nibbles 3D
Name[fr]=Nibbles 3D
Comment=Nibbles 3D — Krackhead Productions
Exec=$LINUX/dist/nibbles3d/nibbles3d
Icon=$LINUX/dist/nibbles3d/nibbles3d.png
Terminal=false
Categories=Game;ArcadeGame;
StartupNotify=true
EOF
  chmod +x "$LINUX/dist/bureau/Nibbles 3D.desktop"
fi

echo "Paquet prêt : $LINUX/dist"
echo "Binaire Pong 3D : $LINUX/build/pong3d"
