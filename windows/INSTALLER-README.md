# Pong 3D + Nibbles 3D — paquet Windows et installeur

**Krackhead Productions**  
Cible : Windows 10 et Windows 11, 64 bits.

Ce dossier décrit le **pack portable** et l’**installeur Inno Setup**. Il ne remplace pas `windows/README.md` (compilation du client) ni `windows/package.sh` (zip historique utilisé par la CI).

## Bilan technique (client PC sur `main`)

| Élément | État |
|---|---|
| Client | `Pong3D.exe` x64, sous-système Windows GUI, Direct3D 11 |
| Compilation | `bash windows/build.sh` (MinGW-w64) ou CMake + MSVC |
| CI | `.github/workflows/windows.yml` : `package.sh` puis smoke Wine |
| Son | XAudio2 chargé à l’exécution (`xaudio2_9.dll`) |
| Manette | XInput chargé à l’exécution |
| Assets | le renderer lit `assets\textures-cc0` et `assets\hdri-cc0` **à côté de l’exe** |
| DPI | le processus appelle déjà Per-Monitor V2 ; `windows/app.manifest` déclare la même politique pour Windows |
| Installeur actuel | `install.bat` copie vers `%LOCALAPPDATA%\Pong3D` (pas de désinstalleur Windows) |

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
5. copie les assets **s’ils sont dans le dépôt** (textures CC0, HDRI, polices, drinks, planète, icône) sans échouer si un dossier manque ;
6. écrit `windows/dist/Pong3D-Nibbles3D-portable-<version>.zip` et le fichier `.sha256`.

`PG_SKIP_BUILD=1` réutilise un exe déjà compilé. `PG_SKIP_INNO=1` saute la tentative Inno Setup.

### Jouer depuis le zip

1. Extraire l’archive.
2. Ouvrir le dossier `Pong3D-portable`.
3. Lancer `Pong3D.exe`.
4. Laisser `Pong3D.exe.manifest` et les DLL à côté de l’exe.
5. Ne pas séparer le dossier `assets` de l’exécutable.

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

- marque **Krackhead Productions**, titre **Pong 3D + Nibbles 3D** ;
- s’installe sans droits admin dans `%LOCALAPPDATA%\Krackhead Productions\Pong 3D` ;
- crée un raccourci dans le Menu Démarrer (groupe Krackhead Productions) ;
- propose un raccourci Bureau **optionnel** (case décochée par défaut) ;
- enregistre un désinstalleur Windows (Paramètres → Applications) ;
- à la désinstallation, retire le dossier d’installation. Les préférences restent dans `%APPDATA%\Pong3D`.

## Utiliser l’installeur

1. Lancer `Pong3D-Nibbles3D-Setup-1.0.0.exe`.
2. Choisir le français ou l’anglais.
3. Garder le dossier proposé, ou en choisir un autre.
4. Cocher « Créer une icône sur le Bureau » si souhaité.
5. Terminer, puis lancer le jeu depuis le Menu Démarrer ou la dernière page de l’assistant.

Désinstallation : Paramètres Windows → Applications → **Pong 3D + Nibbles 3D** → Désinstaller. On peut aussi utiliser le raccourci « Désinstaller Pong 3D + Nibbles 3D » du Menu Démarrer.

## Contrôles (rappel)

| Entrée | Action |
|---|---|
| W A S D | raquette du joueur |
| Flèches | seconde raquette, ou le joueur en solo |
| Entrée ou Espace | valider, passer l’intro |
| Échap / P | pause |
| F11 ou Alt+Entrée | plein écran |
| 5 clics sur Ozzy | Nibbles 3D (si le client de cette build l’expose) |

## Fichiers de ce chantier

- `windows/pack-windows.sh` — pack portable + contrôles PE
- `windows/installer.iss` — script Inno Setup 6
- `windows/app.manifest` — manifeste High-DPI / Windows 10-11
- `windows/INSTALLER-README.md` — ce document
- `windows/pong3d.ico` — icône Windows dérivée de `assets/icon`

Ces fichiers sont autonomes : ils ne réécrivent pas le rendu D3D11, ni `windows/package.sh`, ni `windows/README.md`.
