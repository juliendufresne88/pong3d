# Licences — port portable Pong 3D (ports-20261130)

| Composant | Où | Licence | Obligation |
|---|---|---|---|
| Cœur Pong 3D (`core-snapshot/`) | tous les builds | code du projet (Krackhead Productions) | — |
| Client portable (`src/main.c`, `src/glload.h`, `src/glibc_*`) | tous les builds | code du projet | — |
| **SDL 2.30.9** (libsdl.org) | `SDL2.dll` (Windows), lié en statique (Linux), Homebrew (validation Mac) | **zlib** | Aucune attribution obligatoire dans le jeu ; ne pas présenter une version modifiée comme l'originale ; garder l'avis de licence dans les sources redistribuées. Texte : https://github.com/libsdl-org/SDL/blob/release-2.30.9/LICENSE.txt |
| Runtime GCC (libgcc) lié en statique, Windows | `Pong3D*.exe` | GPLv3 + **GCC Runtime Library Exception** | Aucune obligation pour un binaire compilé avec GCC. |
| mingw-w64 CRT / winpthreads (en-têtes et amorce, statique) | `Pong3D*.exe` | domaine public / licence type MIT (ZPL) | Garder l'avis dans la documentation livrée. |
| glibc (Linux, liée dynamiquement, pas fournie) | système | LGPL 2.1+ | Rien : liaison dynamique au système. |
| OpenGL : pilote du système (opengl32, libGL, Mesa…) | système, pas fourni | — | — |

Aucune texture, police, musique ni voix externe n'est utilisée par le port : les couleurs des drapeaux sont reprises
des tables de `SectionTables.swift` (aplats de couleurs, pas d'images), la police est la police 5x7 du cœur et la
musique est synthétisée par le cœur (`audio.c`).

Mesa llvmpipe et Xvfb ont servi uniquement aux tests sur la machine de compilation ; ils ne sont pas redistribués.
