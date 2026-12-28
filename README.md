# Pong 3D

Squelette d’un Pong en 3D, même cadre que Bloc Fugère 3D : cœur C portable, client macOS Swift + Metal, client Windows (ébauche C++ / D3D11), paquet Swift 6.

Ce dépôt est **nouveau** et indépendant. Il ne remplace pas et ne modifie pas Bloc Fugère 3D.

Le nom d’entreprise affiché à l’intro est **Krackhead Productions**. Le titre est **Pong 3D**.

Deux clients partagent le même cœur :

| | macOS | Windows |
|---|---|---|
| Langage | Swift | C++ |
| Image | Metal, MetalKit, `MTKView` | Direct3D 11 |
| Son | `AudioQueue` + anneau C | XAudio2 (anneau du cœur) |

## Dépôt

```
core/                 cœur C portable (états, scène, raquettes, balle, intro, physique, menu)
  include/pong3d.h
  src/
  tests/test_core.c
  Makefile
macos/                client Swift + Metal
  build.sh
  Info.plist
  Sources/Pong3D/
windows/              client C++ / D3D11 jouable (MinGW-w64 ou MSVC)
  README.md           commande de build, paquet zip, contrôles
  build.sh            cross-compilation Linux → exe x64
  CMakeLists.txt
  src/
assets/placeholders/  références, pas de gros fichiers média
Package.swift         paquet Swift qui compile le cœur et l’app Mac
PLAN-EQUIPE.md        propriétaire de chaque module
```

## Contrôles (prévus)

| Touche | Action |
|---|---|
| W / S | raquette gauche (haut / bas) |
| A / D | raquette gauche (gauche / droite, axe X) |
| Flèches | raquette droite |
| Entrée ou Espace | menu, sauter l’intro, recommencer |
| P ou Échap | pause |
| Q (en pause) | retour au menu |

La logique de jeu (rebonds, pointage, IA, menus) est dans `core/`. Le client Windows la rend et la joue : `windows/README.md`.

## Compiler et lancer sur Mac

Outils : macOS 13 ou plus, Apple Silicon, Xcode Command Line Tools, Swift 6.

```bash
# tests du cœur (inclut Nibbles 3D)
make -C core test

# binaire Swift (sans lancer le jeu)
swift build -c release --product Pong3D

# paquet .app (sans l’ouvrir)
bash macos/build.sh
```

La CI macOS (`.github/workflows/macos.yml`) relance `make -C core test` et
`bash macos/build.sh` (signature ad hoc, sans certificat Apple payant).

Classement en ligne : tant que `PongLeaderboardURL` est vide, le Mac reste sur
le classement local. Pour brancher Cloudflare D1, voir `server/README.md`.

Ne pas lancer le jeu tant que les modules n’ont pas été remplis par l’équipe.

## v2 (en cours)

- Menus à pages : Jouer, Mode de jeu, Règles, Monde, Contrôles, Options, Statistiques.
- 5 mondes (Néon, Espace, Plage tropicale, Rétro arcade, Disco) : couleurs, décor animé et musique originale synthétisée.
- Adversaire : Facile, Normal, Difficile, Expert ; séries en 1, 3 ou 5 manches ; statistiques sauvegardées.
- Votre raquette est par défaut la plus proche de la caméra (option « Votre raquette »).
- Entrées actives ensemble : clavier (touches réassignables), manette (DualSense ou autre), souris ou trackpad.
- Version de travail séparée : `bash macos/build-wip.sh` → `macos/wip/Pong 3D WIP.app` (ne touche pas à `macos/Pong 3D.app`).
- Licences des polices et de la musique : voir `LICENCES.md`.
