# Plan d’équipe — Pong 3D (squelette)

Projet : `/Users/juliendufresne/Pong3D`

Chaque bot travaille **uniquement** dans les fichiers de son module, sauf accord
explicite. Le cœur d’intégration (Master-Bait) relie les appels. Ne pas modifier
Bloc Fugère 3D, `~/TetrisGilligan` ni `~/bf-combined`.

## Compilation

Depuis `/Users/juliendufresne/Pong3D` :

```bash
# Tests du cœur C (AddressSanitizer + UBSan)
make -C core test

# Client Mac (Swift 6 + Metal), sans lancer le jeu
swift build -c release --product Pong3D

# Paquet .app, sans l’ouvrir
bash macos/build.sh
```

## Modules et propriétaires

### Scène (terrain, caméra, éclairage) — La Tannante

- `/Users/juliendufresne/Pong3D/core/src/scene.c`

Fournit les dimensions du terrain 3D, la caméra (`pg_scene_camera`) et la lumière
directionnelle (`pg_scene_light`). Brancher ici le cadre, les bandes et l’ambiance.

### Raquettes — Mousse de nombril

- `/Users/juliendufresne/Pong3D/core/src/paddles.c`

Deux raquettes (gauche / droite), reset, lecture de pose, et `pg_paddles_tick`
pour l’entrée. La réponse et les limites précises restent à calibrer.

### Balle — Mardàmanger

- `/Users/juliendufresne/Pong3D/core/src/ball.c`

Position, rayon, vitesse, reset au centre. Le déplacement réel sera branché
par la physique ; ce module possède l’état de la balle.

### Intro — Madame Proprette Kosinski

- `/Users/juliendufresne/Pong3D/core/src/intro.c`

Même mécanisme que Bloc Fugère 3D : phase `PG_PHASE_INTRO` au lancement,
lignes chronométrées, saut par Entrée / Espace. Textes figés :

- titre : `Pong 3D`
- entreprise : `Krackhead Productions`

Remplacer le placeholder (zoom / rotation) par la vraie intro, sans copier
les gros médias de Bloc Fugère 3D.

### Physique / collisions — Priorités du jour

- `/Users/juliendufresne/Pong3D/core/src/physics.c`

`pg_physics_tick` : rebonds mur / raquette, sortie de but, pointage. Tout est
en `TODO`. Ne pas écrire la logique dans `ball.c` ou `paddles.c`.

### Menu + tests — Monsieur Bonheur

- `/Users/juliendufresne/Pong3D/core/src/menu.c`
- `/Users/juliendufresne/Pong3D/core/src/font.c`
- `/Users/juliendufresne/Pong3D/core/tests/test_core.c`

Textes d’interface, transitions titre / pause / fin, glyphes pour le HUD,
et la batterie de tests (`make -C core test`).

### Intégration / cœur — Master-Bait

Fichiers d’architecture, de boucle et de construction (ne pas y mettre la
logique propre à un autre module) :

- `/Users/juliendufresne/Pong3D/core/include/pong3d.h`
- `/Users/juliendufresne/Pong3D/core/src/internal.h`
- `/Users/juliendufresne/Pong3D/core/src/game.c`
- `/Users/juliendufresne/Pong3D/core/src/math3d.c`
- `/Users/juliendufresne/Pong3D/core/src/mesh.c`
- `/Users/juliendufresne/Pong3D/core/src/audio.c`
- `/Users/juliendufresne/Pong3D/core/Makefile`
- `/Users/juliendufresne/Pong3D/Package.swift`
- `/Users/juliendufresne/Pong3D/.gitignore`
- `/Users/juliendufresne/Pong3D/README.md`
- `/Users/juliendufresne/Pong3D/PLAN-EQUIPE.md`
- `/Users/juliendufresne/Pong3D/macos/build.sh`
- `/Users/juliendufresne/Pong3D/macos/Info.plist`
- `/Users/juliendufresne/Pong3D/macos/Sources/Pong3D/App.swift`
- `/Users/juliendufresne/Pong3D/macos/Sources/Pong3D/Renderer.swift`
- `/Users/juliendufresne/Pong3D/windows/CMakeLists.txt`
- `/Users/juliendufresne/Pong3D/windows/src/platform.h`
- `/Users/juliendufresne/Pong3D/windows/src/main.cpp`
- `/Users/juliendufresne/Pong3D/windows/src/renderer_d3d11.cpp`
- `/Users/juliendufresne/Pong3D/windows/src/audio_xaudio.cpp`
- `/Users/juliendufresne/Pong3D/assets/placeholders/README.md`

`game.c` orchestre seulement : `create` / `tick` / `view`, et appelle les
modules. `App.swift` reprend la boucle de frame (`MTKView` 60 Hz, `pg_game_tick`,
audio, dessin). `Renderer.swift` dessine le terrain, les raquettes, la balle
et l’intro à partir des données du cœur.

## Ordre de travail suggéré

1. La Tannante — cadre et caméra stables.
2. Mousse de nombril + Mardàmanger — poses visibles.
3. Priorités du jour — collisions et score.
4. Madame Proprette Kosinski — intro finale.
5. Monsieur Bonheur — menu, HUD, tests verts.
6. Master-Bait — assemblage, build Mac, pas de lancement tant que ce n’est pas demandé.
