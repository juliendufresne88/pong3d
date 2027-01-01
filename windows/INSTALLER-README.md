# Pong 3D + Nibbles 3D — paquet Windows et installeur

**Krackhead Productions**  
Cible : Windows 10 et Windows 11, 64 bits.

Ce dossier décrit le **pack portable** et l’**installeur Inno Setup**. Il ne remplace pas `windows/README.md` (compilation du client). Le zip CI reste produit par `windows/package.sh`, que cette PR met à jour pour passer par `windows/stage-assets.sh`.

## Bilan technique (client PC sur `main`)

| Élément | État |
|---|---|
| Client | `Pong3D.exe` x64, sous-système Windows GUI, Direct3D 11 |
| Nibbles 3D | hébergé dans `Pong3D.exe` (`--game nibbles`). Pas d’exe Windows séparé sur `main` |
| Compilation | `bash windows/build.sh` (MinGW-w64) ou CMake + MSVC |
| CI | `.github/workflows/windows.yml` : `package.sh`, smoke Wine, Inno Setup sous Wine + `xvfb-run` (wineboot compris), pack portable, vérification du setup (`innoextract` + comparaison avec le stage, `sha256sum -c`) |
| Son | XAudio2 ; `pg_audio_fs.c` cherche `assets\audio` **à côté de l’exe** |
| Manette | XInput chargé à l’exécution |
| Assets | textures, HDRI, polices, planète, drinks **et** `assets/audio` à côté de l’exe |
| DPI | le processus appelle déjà Per-Monitor V2 ; `windows/app.manifest` déclare la même politique |
| Installeur | Inno Setup 6 (`windows/installer.iss`). Ni le zip CI ni le pack portable n’embarquent `installer.bat` |

Imports PE typiques d’un build MinGW win32 sur cette chaîne :

- système : `d3d11`, `D3DCOMPILER_47`, `GDI32`, `KERNEL32`, `msvcrt`, `ole32`, `USER32`, `WINMM`, `WS2_32`
- MinGW dynamiques : `libgcc_s_seh-1.dll`, `libstdc++-6.dll`
- `libwinpthread-1.dll` : lien statique / non importé avec le thread model win32

Les DLL système restent dans Windows 10/11. Les deux DLL MinGW **doivent** voyager avec l’exe, sinon le jeu ne démarre pas.

## Produire le pack portable

Outils : MinGW-w64, CMake, `zip`, `python3`, `x86_64-w64-mingw32-objdump`.

```bash
bash windows/pack-windows.sh
```

Le script :

1. compile le client Release via `windows/build.sh` ;
2. vérifie que `Pong3D.exe` est un PE32+ AMD64 ;
3. lit les imports avec `objdump` et refuse le paquet si une DLL MinGW manque ;
4. indique si libgcc, libstdc++ et winpthread sont liés en dynamique ou en statique ;
5. copie l’exe, les DLL, `LISEZMOI.md` (`windows/README.md`), les licences, puis via `windows/stage-assets.sh` les textures CC0, HDRI, polices, planète, drinks et **`assets/audio` au complet** (`manifest.txt`, `intro-bed.wav`, `sfx/` avec ses 21 WAV et `manifest_sfx.json`) à côté de l’exe, là où `pg_audio_fs.c` le cherche. Ni le pack portable ni le zip CI n’incluent `installer.bat` : l’installeur Windows est Inno Setup ;
6. refuse le paquet si `assets/audio` manque, si un des 21 WAV SFX manque, ou si un fichier exigé par `package.sh` est absent ;
7. ajoute le manifeste DPI, l’icône, `INSTALLATEUR.md` et `Nibbles 3D.cmd` ;
8. écrit `windows/dist/Pong3D-Nibbles3D-portable-<version>.zip` et le fichier `.sha256`.

`PG_SKIP_BUILD=1` réutilise un exe déjà compilé. `PG_SKIP_INNO=1` saute la tentative Inno Setup.

### Jouer depuis le zip

1. Extraire l’archive.
2. Ouvrir le dossier `Pong3D-portable`.
3. Lancer `Pong3D.exe` pour Pong 3D, ou `Nibbles 3D.cmd` pour Nibbles 3D.
4. Laisser `Pong3D.exe.manifest`, les DLL et le dossier `assets` (dont `assets\audio`) à côté de l’exe.
5. Ne pas séparer le dossier `assets` de l’exécutable : `pg_audio_fs.c` lit `{dossier de l’exe}\assets\audio`.

Vérifier l’archive :

```bash
sha256sum -c windows/dist/Pong3D-Nibbles3D-portable-*.zip.sha256
```

(se placer dans `windows/dist` avant `sha256sum -c`, ou adapter le chemin).

## Compiler l’installeur Inno Setup

Prérequis : [Inno Setup 6](https://jrsoftware.org/isinfo.php) (6.3 ou plus) sur une machine Windows.

```bat
bash windows/pack-windows.sh
"C:\Program Files (x86)\Inno Setup 6\ISCC.exe" windows\installer.iss
```

Sortie : `windows\dist\Pong3D-Nibbles3D-Setup-1.0.0.exe`.

L’installeur :

- marque **Krackhead Productions**, titres **Pong 3D** et **Nibbles 3D** ;
- s’installe sans droits admin dans `%LOCALAPPDATA%\Krackhead Productions\Pong 3D` ;
- copie le stage entier, donc `assets\audio` à côté de `Pong3D.exe` ;
- crée les raccourcis Menu Démarrer **Pong 3D** et **Nibbles 3D** (groupe Krackhead Productions) ;
- propose les mêmes raccourcis Bureau **en option** (case décochée par défaut) ;
- lance Nibbles 3D avec `Pong3D.exe --game nibbles`, ou `Nibbles3D.exe` si ce binaire est dans le stage ;
- enregistre un désinstalleur Windows (Paramètres → Applications) ;
- à la désinstallation, retire le dossier d’installation. Les préférences restent dans `%APPDATA%\Pong3D`.

Le script `.iss` refuse de compiler si le stage n’a pas `Pong3D.exe`, les polices, `manifest.txt`, `intro-bed.wav`, `manifest_sfx.json`, ou l’un des 21 WAV listés dans `assets/audio/sfx/manifest_sfx.json`. `windows/stage-assets.sh` génère `windows/dist/sfx-guard.iss` à partir de ce manifeste ; `installer.iss` l’inclut.

## Utiliser l’installeur

1. Lancer `Pong3D-Nibbles3D-Setup-1.0.0.exe`.
2. Choisir le français ou l’anglais.
3. Garder le dossier proposé, ou en choisir un autre.
4. Cocher « Créer une icône sur le Bureau » si souhaité.
5. Terminer, puis lancer **Pong 3D** ou **Nibbles 3D** depuis le Menu Démarrer.

Désinstallation : Paramètres Windows → Applications → **Pong 3D + Nibbles 3D** → Désinstaller. On peut aussi utiliser le raccourci « Désinstaller Pong 3D + Nibbles 3D » du Menu Démarrer.

## Contrôles (rappel)

| Entrée | Action |
|---|---|
| W A S D | raquette du joueur |
| Flèches | seconde raquette, ou le joueur en solo |
| Entrée ou Espace | valider, passer l’intro |
| Échap / P | pause |
| F11 ou Alt+Entrée | plein écran |
| 5 clics sur Ozzy | Nibbles 3D |
| `--game nibbles` | lance Nibbles 3D directement |

## Fichiers de ce chantier

- `windows/pack-windows.sh` — pack portable + contrôles PE + audio complet
- `windows/stage-assets.sh` — copie et vérification des assets, partagée avec `package.sh`
- `windows/verify-setup.sh` — SHA-256 du setup, extraction `innoextract`, comparaison avec le stage
- `windows/installer.iss` — script Inno Setup 6
- `windows/app.manifest` — manifeste High-DPI / Windows 10-11
- `windows/INSTALLER-README.md` — ce document
- `windows/pong3d.ico` — icône Windows dérivée de `assets/icon`

Le rendu D3D11 et `core/src/font.c` restent inchangés. Cette PR met à jour `windows/package.sh` pour appeler `windows/stage-assets.sh`, comme `windows/pack-windows.sh`, et pour refuser `installer.bat` dans le zip CI.

La CI initialise le préfixe Wine avec `xvfb-run wineboot -u` avant d’installer Inno Setup. Un `wineboot` sans `DISPLAY` laisse le pilote d’affichage nul : l’installeur Inno, même sous `xvfb-run` ensuite, quitte alors avec le code 1 (`Invalid window handle`) et `ISCC.exe` n’est pas installé.
