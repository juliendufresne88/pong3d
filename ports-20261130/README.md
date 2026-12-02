# Pong 3D — port portable Windows / Linux (et validation Mac)

Dossier créé le 2026-11-30 à 14 h 17 (heure de Toronto). Rien d'autre dans `~/Pong3D` n'a été modifié.

Ce port fait tourner **le même cœur C** que la version Mac (`core-snapshot/`, copie figée du `core/` à 14 h 17,
empreintes SHA-256 dans `core-snapshot/SNAPSHOT-DATE.txt`, pas de dépôt git donc pas de numéro de commit).
Seul le client change : Swift + Metal + AppKit + AudioQueue sont remplacés par **SDL2** (fenêtre, clavier,
manette, souris, son) et **OpenGL 3.3 core** (image), dans un seul fichier C (`src/main.c`).

## Audit : ce qui dépend de macOS dans la version Mac

| Partie | Version Mac | Portable ? | Dans le port |
|---|---|---|---|
| Cœur `core/src/*.c` (jeu, physique, IA, menus, tournoi, classement, foule, audio synthétisé, réseau sérialisé) | C11 + libc + libm | **Oui**, compile tel quel avec gcc, clang et mingw-w64 | repris sans modification |
| Fenêtre, clavier, souris (`App.swift`) | AppKit, `NSEvent.keyCode` | Non | SDL2 ; les touches SDL sont traduites en codes clavier macOS pour garder les liaisons et les préférences du cœur |
| Manette | GameController.framework | Non | SDL GameController → `pg_pad_mask` |
| Image (`Renderer.swift`, `Section*.swift`, `PlanetTravel.swift`…) | Metal, MetalKit | Non | OpenGL 3.3, rendu instancié |
| Son | AudioQueue | Non | SDL audio, même `pg_audio_render` / `pg_audio_read` |
| Préférences | UserDefaults | Non | fichier `prefs.txt` dans le dossier de préférences SDL (`%APPDATA%\CrackheadProductions\Pong3D\`, `~/.local/share/CrackheadProductions/Pong3D/`) |
| Réseau (`Netplay.swift`) | Network.framework | Non | **pas porté** (voir « Ce qui reste ») |
| Tournoi (`Tournament.swift`) | Swift, logique sur `pg_tour_*` | logique portable | **reporté en C**, même règles (8 ou 16 pays, séries au meilleur de 1 à 7) |

## Ce qui est jouable dans le port

Intro, menu complet du cœur (toutes les pages et options, réassignation des touches), choix du pongiste (30),
choix de l'arène (27, avec la palette du drapeau), briefing, transition, partie (raquettes, balle, ombre, aide de
visée, traînée, particules, HUD, service 3-2-1, pause, fin de manche et de série), **Tournoi des nations** (touche T
au menu), clavier, souris (la raquette suit le pointeur), manette, musique et sons du cœur.

## Préréglages de qualité (F2 en jeu, ou `--quality low|medium|high`)

| | Basse | Moyenne | Haute |
|---|---|---|---|
| Échelle de rendu 3D | 75 % | 100 % | 100 % |
| Anticrénelage MSAA | non | 2x | 4x |
| Foule (spectateurs) | aucune | 320 | 1 400 |
| Ville au loin | aucune | 48 tours | 180 tours + fenêtres |
| Étoiles | 0 | 150 | 600 |
| Particules / traînée | non | oui | oui |
| Reflets spéculaires | non | oui | oui |
| Sphère de la balle | 10x14 | 16x24 | 24x36 |
| Objets dessinés (mesuré) | ≈ 70 | ≈ 960 | ≈ 4 750 |

Basse = OpenGL 3.3 sans effet lourd. Le choix est gardé dans `qualite.txt`. Le texte (HUD, menus) est toujours
dessiné à la pleine résolution, même quand la 3D est à 75 %.

**Cadence** : vsync par défaut. Si le pilote cale la vsync à la moitié de l'écran (vu sur la Surface Laptop 4 :
32 FPS alors qu'une image coûte moins de 1 ms), le jeu passe tout seul à un limiteur logiciel à la fréquence de
l'écran et l'écrit dans la console. Options : `--fps-cap 60`, `--no-vsync`, `--no-autopace`.

## Différences avec la version Mac (simplifications documentées)

- **Arènes** : gradins, bannières et piliers en blocs aux couleurs du drapeau (3 couleurs par arène), pas les
  modèles détaillés de `SectionArenes.swift` / `SectionTables.swift` ni les textures CC0.
- **Foule** : spectateurs en blocs qui sautent au rythme de la musique ; pas la foule « intelligente » de
  `SectionFoule.swift` (soutien par camp, ferveur). Le calcul `pg_crowd_*` existe dans le cœur mais n'est pas affiché.
- **Ville** : tours simples en anneau ; pas la ville de `SectionVille.swift` (80 000 fenêtres, autos volantes).
- **Ciel** : étoiles en points ; pas de `SectionEtoiles.swift`, pas de feux d'artifice (`Fireworks.swift`).
- **Planète / transition 3D** (`PlanetTravel.swift`) : remplacée par un écran de transition (nom, histoire de la
  salle, barre de progression). Pas de globe.
- **Phare** (`SectionPhare.swift`), décors régionaux (`RegionScenery.swift`), raquettes 3D détaillées
  (`Rackets.swift`), personnages en fil de fer, arbitre et caméos : **non portés** (les raquettes sont des blocs).
- **Dialogue « Quitter »** : version simple (Échap au menu principal, Entrée = oui).
- **Réseau** (hôte / LAN / code) : non porté.
- **Police** : police 5x7 du cœur, en majuscules (les accents sont repliés, comme le prévoit `pg_glyph_fold`).
- Le livre d'histoires (`StoryBook.swift`) n'est pas affiché.

## Lancer

- **Windows x64** : `builds/windows-x64/Pong3D.exe` (garder `SDL2.dll` à côté). `Pong3D-console.exe` = même jeu
  avec une console, pour les mesures.
- **Linux x86_64** : `builds/linux-x86_64/pong3d` (SDL2 incluse dans le binaire ; demande glibc 2.34+ et un pilote
  OpenGL 3.3 : Mesa sur Intel/AMD, ou pilote NVIDIA). X11 et Wayland.
- **Mac** : la version officielle reste l'app Swift + Metal. `build-port-mac.sh` compile le port pour validation
  (`builds/macos-validation/pong3d-port`, lié à la SDL2 de Homebrew, pas distribuable tel quel).

Touches : celles du menu Contrôles du cœur (W A S D, flèches, Entrée/Espace, Échap, P, Q), plus F2 qualité, F3
compteur FPS, F11 plein écran, T tournoi (au menu).

Mesure : `Pong3D-console.exe --bench low,medium,high --bench-secs 20 [--fullscreen] [--no-vsync]`. En mesure, le
jeu joue seul, ne fait aucun son et n'écrit aucun fichier.

## Recompiler

- Linux : `build-linux.sh` (CMake ; `SDL2_DIR` vers une SDL2 statique pour un binaire distribuable).
- Windows (compilation croisée) : `build-windows-cross.sh` avec `SDL2_MINGW` = dossier `x86_64-w64-mingw32` de
  `SDL2-devel-2.30.9-mingw.tar.gz`. MSVC : `cmake -S . -B b -DSDL2_DIR=...` avec SDL2-devel-2.30.9-VC.
- Mac : `build-port-mac.sh` (Homebrew `sdl2`). **Ne lance pas** `macos/build.sh`.

## Fichiers

```
core-snapshot/         copie du cœur C (14 h 17) + SNAPSHOT-DATE.txt
src/                   client SDL2 + OpenGL 3.3, chargeur GL, compat glibc
CMakeLists.txt         Windows (mingw / MSVC), Linux, macOS
toolchain-mingw64.cmake
build-linux.sh  build-windows-cross.sh  build-port-mac.sh
builds/linux-x86_64/   builds/windows-x64/   builds/macos-validation/
captures/              captures du port (Basse, Moyenne, Haute, menus)
mesures/               sorties brutes des mesures FPS
EXIGENCES.md  LICENSES.md
```
