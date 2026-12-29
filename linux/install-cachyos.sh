#!/usr/bin/env bash
# Installe Pong 3D et Nibbles 3D pour l'utilisateur courant.
# Réutilise les chemins déjà présents sur CachyOS :
#   ~/.local/share/krackhead-productions/bin/pong-3d
#   ~/.local/share/krackhead-productions/bin/nibbles-3d
#   /home/julien/Bureau/Pong 3D.desktop
#   /home/julien/Bureau/Nibbles 3D.desktop
# Ne crée pas de doublon et ne supprime aucun autre jeu.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LINUX="$ROOT/linux"
PREFIX="${PONG3D_PREFIX:-$HOME/.local/share/krackhead-productions}"
BIN_DIR="${PONG3D_BIN:-$PREFIX/bin}"
SHARE_DIR="${PONG3D_SHARE:-$PREFIX/share}"
DESKTOP_DIR="${PONG3D_DESKTOP:-}"

if [[ -z "$DESKTOP_DIR" ]]; then
  if [[ -d /home/julien/Bureau ]]; then
    DESKTOP_DIR=/home/julien/Bureau
  elif [[ -d "$HOME/Bureau" ]]; then
    DESKTOP_DIR="$HOME/Bureau"
  elif [[ -d "$HOME/Desktop" ]]; then
    DESKTOP_DIR="$HOME/Desktop"
  else
    DESKTOP_DIR="$HOME/Bureau"
    mkdir -p "$DESKTOP_DIR"
  fi
fi

if [[ ! -x "$LINUX/build/pong3d" ]]; then
  bash "$LINUX/build.sh"
fi

mkdir -p "$BIN_DIR" "$SHARE_DIR" "$HOME/.local/share/applications" \
  "$HOME/.local/share/icons/hicolor/256x256/apps"
install -m 0644 "$ROOT/assets/fonts/Audiowide-Regular.ttf" "$SHARE_DIR/"
install -m 0644 "$ROOT/assets/fonts/Exo2.ttf" "$SHARE_DIR/"
install -m 0644 "$ROOT/assets/fonts/OFL-Audiowide.txt" "$SHARE_DIR/"
install -m 0644 "$ROOT/assets/fonts/OFL-Exo2.txt" "$SHARE_DIR/"
# PhysX est lié en statique dans pong-3d. La licence accompagne le binaire.
install -m 0644 "$LINUX/third_party/physx/LICENSE.md" "$SHARE_DIR/PHYSX-LICENSE.md"
if [[ -d "$ROOT/assets/audio" ]]; then
  mkdir -p "$PREFIX/assets" "$BIN_DIR/assets" "$SHARE_DIR/assets"
  rm -rf "$PREFIX/assets/audio" "$BIN_DIR/assets/audio" "$SHARE_DIR/assets/audio"
  cp -R "$ROOT/assets/audio" "$PREFIX/assets/audio"
  cp -R "$ROOT/assets/audio" "$BIN_DIR/assets/audio"
  cp -R "$ROOT/assets/audio" "$SHARE_DIR/assets/audio"
fi

install_game() {
  local bin_name="$1" title="$2" src_bin="$3" icon="$4" icon_name="$5"
  local dest_bin="$BIN_DIR/$bin_name"
  local dest_icon="$SHARE_DIR/$icon_name.png"
  local desk_home="$DESKTOP_DIR/$title.desktop"
  local desk_app="$HOME/.local/share/applications/$title.desktop"

  install -m 0755 "$src_bin" "$dest_bin"
  install -m 0644 "$icon" "$dest_icon"
  install -m 0644 "$icon" "$HOME/.local/share/icons/hicolor/256x256/apps/$icon_name.png"

  cat > "$desk_home" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=$title
Name[fr]=$title
Comment=$title — Krackhead Productions
Comment[fr]=$title — Krackhead Productions
Exec=$dest_bin
Icon=$dest_icon
Path=$BIN_DIR
Terminal=false
Categories=Game;ArcadeGame;
StartupNotify=true
EOF
  chmod +x "$desk_home"
  cp "$desk_home" "$desk_app"
  chmod +x "$desk_app"
  if command -v gio >/dev/null 2>&1; then
    gio set "$desk_home" metadata::trusted true 2>/dev/null || true
  fi
  echo "Installé : $dest_bin"
  echo "Icône bureau : $desk_home"
}

install_game pong-3d "Pong 3D" "$LINUX/build/pong3d" "$LINUX/icons/pong3d.png" pong-3d

if [[ -x "$LINUX/build/nibbles3d" ]]; then
  install_game nibbles-3d "Nibbles 3D" "$LINUX/build/nibbles3d" "$LINUX/icons/nibbles3d.png" nibbles-3d
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$HOME/.local/share/applications" >/dev/null 2>&1 || true
fi

echo
echo "Double-cliquez l'icône sur $DESKTOP_DIR pour lancer le jeu."
echo "Les autres jeux du Bureau ne sont pas modifiés."
echo "Session Wayland : SDL2 choisit Wayland, puis X11 en repli."
