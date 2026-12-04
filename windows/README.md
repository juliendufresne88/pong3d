# Pong 3D — client Windows

Executable x64 qui joue le coeur C partage avec le client macOS (`core/`).
Direct3D 11 dessine l'arene, les raquettes, la balle, le score et les menus.
XAudio2 joue la musique et les effets synthetises par le coeur.
XInput lit la manette. Aucun CUDA, aucun pilote NVIDIA.

Fenetre par defaut : 1280x720, redimensionnable. Plein ecran sans bord
(F11 ou Alt+Entree, aussi l'option du menu). Alt+F4 et la croix ferment
le processus. Sur une Surface avec une Iris Xe, la scene tient dans le
budget d'une puce integree (quelques milliers de triangles, vsync 60 Hz).

## Compiler depuis Linux (MinGW-w64)

Outils : `g++-mingw-w64-x86-64`, CMake 3.24+, `zip`.

```bash
bash windows/build.sh
```

Cette commande ecrit la version `1.0.0-windows` plus le SHA court, puis lance exactement :

```bash
cmake -S windows -B windows/build \
    -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_SYSTEM_NAME=Windows \
    -DCMAKE_SYSTEM_PROCESSOR=AMD64 \
    -DCMAKE_C_COMPILER=x86_64-w64-mingw32-gcc \
    -DCMAKE_CXX_COMPILER=x86_64-w64-mingw32-g++ \
    -DCMAKE_RC_COMPILER=x86_64-w64-mingw32-windres \
    -DCMAKE_FIND_ROOT_PATH=/usr/x86_64-w64-mingw32 \
    -DCMAKE_FIND_ROOT_PATH_MODE_PROGRAM=NEVER \
    -DCMAKE_FIND_ROOT_PATH_MODE_LIBRARY=ONLY \
    -DCMAKE_FIND_ROOT_PATH_MODE_INCLUDE=ONLY
cmake --build windows/build --parallel
```

Le binaire est `windows/build/bin/Pong3D.exe`.

Paquet zip (exe, DLL d'execution MinGW, `VERSION.txt`, installeur) :

```bash
bash windows/package.sh
```

Archive : `windows/dist/Pong3D-1.0.0-windows-<sha>.zip`.
Dans le zip, `installer.bat` copie le jeu dans `%LOCALAPPDATA%\Pong3D` et pose un raccourci sur le bureau.

## Compiler avec MSVC

Depuis un invite de developpeur Visual Studio, a la racine du depot :

```bat
cmake -S windows -B windows\build-msvc
cmake --build windows\build-msvc --config Release
```

L'exe est `windows\build-msvc\bin\Pong3D.exe`. MSVC lie `xaudio2.lib`.
Les DLL du systeme (d3d11, dxgi, xaudio2_9, xinput1_4, d3dcompiler_47) ne sont pas a copier : elles sont dans Windows 10 et 11.

## Controles

Memes actions que sur Mac. Les codes par defaut du coeur sont les codes clavier macOS ; le client les traduit depuis les touches Windows, donc WASD, les fleches, Entree, Espace, Echap, P et Q ont le meme role.

| Entree | Action |
|---|---|
| W A S D | raquette du joueur (haut, gauche, bas, droite) |
| Fleches | seconde raquette, ou le joueur en solo |
| Entree ou Espace | valider, passer l'intro, manche suivante |
| Echap | retour, pause, ou confirmation de sortie sur le menu principal |
| P | pause |
| Q | retour au menu depuis la pause |
| F11 ou Alt+Entree | plein ecran |
| Souris | survol et clic des menus ; en jeu, deplace la raquette |
| Manette XInput | stick gauche et croix, A valider, B retour, Start pause |

Les preferences (options, touches, statistiques) sont dans `%APPDATA%\Pong3D\prefs.txt`.
Le classement (Top 10 high scores et historique d'echanges par partie) est dans `%APPDATA%\Pong3D\classement.json`.

## Multijoueur UDP IP a IP (PC <-> PC et Mac <-> PC)

- Protocole binaire partage (`core/src/net.c`, hote autoritaire, port UDP `47474` par defaut).
- Menu **Multijoueur** : **Heberger une partie** (affiche l'IP locale et le code de salon a 10 caracteres), **Rejoindre (reseau local)** (balise UDP port `47473` entre PC), ou **Rejoindre par code ou IP** (accepte `192.168.x.x`, `IP:port`, ou le code de salon ; `Ctrl+V` colle le presse-papiers).
- En dehors du reseau local (Internet), rediriger le port UDP `47474` vers la machine hote et autoriser `Pong3D.exe` dans le pare-feu Windows.
- Auto-test reseau en boucle locale : `Pong3D.exe --net-selftest` (execute aussi par `windows/smoke.sh`).

Verification sans ecran, sous Wine :

```bash
bash windows/package.sh
bash windows/smoke.sh
```

`smoke.sh` exige `wine` et `xvfb`. Il lance l'exe avec `--noaudio` (le son n'est pas le sujet du test), joue l'intro, le menu, le choix du personnage, la salle et le briefing tout seul, puis enregistre une capture de la partie.

## Limites de cette version

- Police 5x7 du coeur : les lettres sortent en capitales, les accents sont ramenes a la lettre de base.
- « Tournoi des nations » ouvre un panneau qui lance un match. Le tableau des series complet reste celui du client Mac.
- Les decors Mac (foule en volume, voyage planete, feux d'artifice, textures CC0) ne sont pas portes. L'arene vient des boites, de la camera et des couleurs du coeur.
- Pas de plein ecran exclusif : le plein ecran est une fenetre sans bord sur l'ecran.
- Sans peripherique audio, le jeu continue en silence au lieu d'ouvrir XAudio2.
