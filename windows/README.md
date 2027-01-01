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

`bash windows/build.sh` produit aussi `pong3d_core.dll` et `pong3d_dll_smoke.exe`.
La DLL est un livrable SDK séparé. Tant que `Pong3D.exe` reste lié en statique,
`pong3d_core.dll` n'entre ni dans le zip ni dans l'installeur. Lier l'exécutable
à la DLL se fera plus tard, dans une autre PR. `dll_smoke` charge la DLL avec
`LoadLibrary` pour vérifier l'API publique.

Paquet zip (exe, DLL d'execution MinGW, `VERSION.txt`) :

```bash
bash windows/package.sh
```

Archive : `windows/dist/Pong3D-1.0.0-windows-<sha>.zip`.
Ni le zip CI (`windows/package.sh`) ni le pack portable (`windows/pack-windows.sh`) n’embarquent `installer.bat`. Extraire le zip et lancer `Pong3D.exe`, ou utiliser l’installeur Inno Setup.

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
| T | Tournoi des nations (menu principal) |
| F11 ou Alt+Entree | plein ecran |
| Souris | survol et clic des menus ; en jeu, deplace la raquette |
| Manette XInput | stick gauche et croix, A valider, B retour, Start pause |
| Nibbles 3D | stick / croix dirigent le serpent, A action, Start ou B pause, Y au menu |

Les preferences (options, touches, statistiques) sont dans `%APPDATA%\Pong3D\prefs.txt`.
Le classement local est dans `%APPDATA%\Pong3D\classement.json`. Sans `PONG_LEADERBOARD_URL`,
le client reste hors ligne et n'affiche que ce fichier. Le record Nibbles 3D est dans
`%APPDATA%\Pong3D\nibbles-record.txt` (fichier distinct du classement Pong).
Les options Nibbles (vitesse de départ, volumes musique / effets) sont dans
`%APPDATA%\Pong3D\nibbles-options.txt`. Touche O ou le bouton **Options Nibbles**
du menu principal. Sans périphérique audio, le client reste jouable en silence.

Nibbles 3D se lance de quatre facons : bouton **NIBBLES 3D** du menu principal,
touche N ou bouton Y de la manette sur ce menu, cinq clics sur Ozzy, ou :

```bat
Pong3D.exe --game nibbles
Pong3D.exe --game pong
Pong3D.exe --from-launcher --fullscreen --no-intro
```

`--from-launcher` saute l'intro. `--fullscreen` active le plein ecran. `--no-intro`
saute la cinematographique. `--game pong` reste le Pong 3D habituel.
Cinq clics sur Ozzy lancent Nibbles 3D sur le plexiglas superieur (Echap pour revenir).
Le Tournoi des nations se lance depuis le menu principal ou la touche T. Le tableau des series
est sauvegarde dans `%APPDATA%\Pong3D\tournoi.txt`.

En partie Nibbles : fleches / WASD / stick / croix, A ou Entree pour l'intro et
le rejeu, P ou Start pour la pause (Reprendre, Recommencer, Retour a Pong 3D).

Tests du parseur d'arguments (Linux, sans Wine) :

```bash
bash windows/test-cli.sh
```

## Multijoueur LAN

Le protocole UDP est celui du coeur C (version 1, port **47474**, types HELLO /
WELCOME / INPUT / SNAP / PING / PONG / BYE). Un PC peut jouer contre un autre PC
ou contre le client Mac.

1. Menu Multijoueur → **Héberger une partie**. Le jeu ouvre UDP 47474 (ou le
   suivant libre jusqu'à 47480) et affiche l'adresse, le port et le code de salon.
2. L'autre joueur rejoint par **code**, par **IP** ou **IP:port**, ou par
   **Rejoindre (réseau local)** (balise Windows sur UDP 47473).
3. Une fois connectés, l'hôte lance la partie (Retour, puis Jouer). L'hôte est
   autoritaire : le client envoie ses touches, l'hôte renvoie l'état.

Pare-feu Windows : autoriser `Pong3D.exe` en UDP. Même Wi-Fi pour le code de
salon (il encode l'IPv4 locale). Ctrl+V colle un code ou une IP dans le champ.

Vérification sans fenêtre :

```bash
wine windows/build/bin/Pong3D.exe --net-selftest
```

Verification sans ecran, sous Wine :

```bash
bash windows/package.sh
bash windows/smoke.sh
```

`smoke.sh` exige `wine` et `xvfb`. Il lance l'exe avec `--noaudio` (le son n'est pas le sujet du test), joue l'intro, le menu, le choix du personnage, la salle et le briefing tout seul, puis enregistre une capture de la partie.

## Limites de cette version

- Police 5x7 du coeur : minuscules et capitales ont des glyphes distincts (hauteur d'x plus petite, hampes et jambages). Les accents francais minuscules et capitales ont chacun un glyphe dedie. Le HUD Windows les dessine avec Arial sans replier la casse. Les autres diacritiques restent ramenes a la lettre de base.
- Le client Windows charge les 10 materiaux CC0 du pack PBR (parquet-gymnase, asphalte-piste, piste-bleue, caoutchouc-gym, acier-brosse, acier-brosse-argent, alu-brosse, verre-nuit, onyx, facade-verre) et les 4 HDRI (hdri-stade, hdri-cirque, hdri-lutte, hdri-orlando) depuis `assets/` a cote de l'executable. Un fichier absent fait retomber la surface sur les couleurs unies du coeur.
- Le paquet zip embarque aussi les polices OFL Audiowide et Exo 2, les textures de la planete et les etiquettes `assets/drinks`. Le rendu Windows s'en sert des que le pipeline les charge ; sinon il garde le repli deja en place (atlas GDI, sphere de transit unie, boisson sans etiquette).
- « Tournoi des nations » affiche le choix de nation, le tableau des series, l'enchainement des matchs jusqu'a la finale et le vainqueur. La progression est conservee entre les matchs et relue depuis `%APPDATA%\Pong3D\tournoi.txt`.
- Les six modeles de raquette, Nibbles 3D, le logo Krackhead Productions, le classement local/en ligne et les paliers Hard as Fuck sont portes.
- Decors Mac portes dans le budget d'une puce integree : foule en volume (visages du coeur, camps, boissons, drapeaux, pas selon le palier graphique), voyage planete (globe Terre 2048, marqueurs des 27 salles, camera qui monte puis plonge), feux d'artifice en fin de partie (fusees et gerbes, plafond 220 particules), textures CC0 / HDRI chargees a cote de l'exe. Le nuanceur culturel Mac, les 14 000 particules HDR et la texture Terre 3840 restent hors de ce client.
- Pas de plein ecran exclusif : le plein ecran est une fenetre sans bord sur l'ecran.
- Sans peripherique audio, le jeu continue en silence au lieu d'ouvrir XAudio2.
