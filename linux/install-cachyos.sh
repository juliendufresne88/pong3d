#!/usr/bin/env bash
# Installe Pong 3D (et Nibbles 3D s'il est compilé) pour l'utilisateur courant.
# Cible : CachyOS / Arch, bureau /home/julien/Bureau, session Wayland.
set -euo pipefail
ROOT="$(cd "$(dirname "$0")/.." && pwd)"
LINUX="$ROOT/linux"
PREFIX="${PONG3D_PREFIX:-$HOME/.local/share/krackhead}"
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

install_game() {
  local id="$1" title="$2" bin="$3" icon="$4"
  local dest="$PREFIX/$id"
  mkdir -p "$dest" "$HOME/.local/share/applications" "$HOME/.local/share/icons/hicolor/256x256/apps"
  install -m 0755 "$bin" "$dest/$id"
  install -m 0644 "$icon" "$dest/$id.png"
  install -m 0644 "$icon" "$HOME/.local/share/icons/hicolor/256x256/apps/$id.png"
  if [[ -f "$LINUX/dist/$id/VERSION.txt" ]]; then
    install -m 0644 "$LINUX/dist/$id/VERSION.txt" "$dest/VERSION.txt"
  fi
  local desk_app="$HOME/.local/share/applications/$id.desktop"
  local desk_home="$DESKTOP_DIR/$title.desktop"
  cat > "$desk_app" <<EOF
[Desktop Entry]
Type=Application
Version=1.0
Name=$title
Name[fr]=$title
Comment=$title — Krackhead Productions
Comment[fr]=$title — Krackhead Productions
Exec=$dest/$id
Icon=$dest/$id.png
Path=$dest
Terminal=false
Categories=Game;ArcadeGame;
StartupNotify=true
EOF
  cp "$desk_app" "$desk_home"
  chmod +x "$desk_app" "$desk_home"
  if command -v gio >/dev/null 2>&1; then
    gio set "$desk_home" metadata::trusted true 2>/dev/null || true
  fi
  echo "Installé : $dest/$id"
  echo "Icône bureau : $desk_home"
}

install_game pong3d "Pong 3D" "$LINUX/build/pong3d" "$LINUX/icons/pong3d.png"

if [[ -x "$LINUX/build/nibbles3d" ]]; then
  install_game nibbles3d "Nibbles 3D" "$LINUX/build/nibbles3d" "$LINUX/icons/nibbles3d.png"
fi

if command -v update-desktop-database >/dev/null 2>&1; then
  update-desktop-database "$HOME/.local/share/applications" >/dev/null 2>&1 || true
fi

echo
echo "Double-cliquez l'icône sur $DESKTOP_DIR pour lancer le jeu."
echo "Session Wayland : SDL2 choisit Wayland, puis X11 en repli."
