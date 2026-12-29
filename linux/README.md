# Pong 3D et Nibbles 3D — clients Linux

Clients natifs x86_64 pour CachyOS (Arch), session Wayland.
Chaque jeu a son binaire et son icône `.desktop`. Marque : **Krackhead Productions**.

Le cœur C (`core/`) est le même que les clients Mac et Windows.
La fenêtre, le son et la manette passent par SDL2 (`sdl2-compat` sur CachyOS).
L'image est OpenGL 3.3 (Mesa). `cmake` n'est pas requis.

## Paquets CachyOS

Déjà prévus sur la machine cible : `gcc`, `g++`, `clang`, `sdl2-compat`, `vulkan-icd-loader`.

Pour compiler il faut aussi les en-têtes :

```bash
sudo pacman -S --needed gcc make pkgconf sdl2-compat mesa libglvnd
```

## Compiler

```bash
bash linux/build.sh
```

Binaires : `linux/build/pong3d` et, ensuite, `linux/build/nibbles3d`.
Paquet local : `linux/dist/`.

## Installer sur le bureau

```bash
bash linux/install-cachyos.sh
```

Le script réutilise les chemins déjà présents sur CachyOS :
`~/.local/share/krackhead-productions/bin/pong-3d` et `nibbles-3d`,
et les icônes `/home/julien/Bureau/Pong 3D.desktop` et `Nibbles 3D.desktop`.
Il ne crée pas de doublon et ne supprime aucun autre jeu.

## Contrôles Pong 3D

| Entrée | Action |
|---|---|
| W A S D | raquette du joueur |
| Flèches | seconde raquette, ou le joueur en solo |
| Entrée ou Espace | valider, passer l'intro |
| Échap | pause, retour, confirmation de sortie |
| P | pause |
| Q | retour au menu depuis la pause |
| F11 ou Alt+Entrée | plein écran |
| B | bandes de rotation de la balle |
| Souris | menus, raquette en jeu |
| Manette | stick / croix, A valider, B retour |

Préférences : `~/.config/krackhead/pong3d/`.

## Vérification sans rester dans le jeu

```bash
linux/build/pong3d --no-intro --play --arena 18 --frames 30 --screenshot /tmp/pong3d.bmp --noaudio
linux/build/nibbles3d --play --frames 40 --screenshot /tmp/nibbles3d.bmp --noaudio
```

## Contrôles Nibbles 3D

| Entrée | Action |
|---|---|
| Flèches ou WASD | direction du serpent |
| Entrée ou Espace | passer l'intro, rejouer |
| P | pause |
| Échap | pause, puis quitter en fin de partie |
| F11 | plein écran |

Record : `~/.config/krackhead/nibbles3d/record.txt`.
