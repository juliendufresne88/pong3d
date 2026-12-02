# Pong 3D (port SDL2 / OpenGL 3.3) — exigences minimales et recommandées

Mesures prises le 2026-11-30 entre 14 h 30 et 15 h (heure de Toronto), mode `--bench` : la raquette du joueur suit
la balle toute seule, 2 s de chauffe puis 20 s par préréglage, sauf mention. Sorties brutes dans `mesures/`.
**M** = mesuré. **E** = estimé (déduit des mesures, pas testé sur la machine nommée).

## 1. Mesures

| Machine | GPU / pilote | Mode | Basse | Moyenne | Haute |
|---|---|---|---|---|---|
| Surface Laptop 4 (Bébé Bouton), i5-1145G7, 16 Go, Windows 11, **sur batterie (33 %)** | Intel Iris Xe, OpenGL 3.3, pilote 32.0.101.7085 | fenêtre 1280x720, sans vsync | **2 150 FPS** moy. (1 % bas 675) | **868** (1 % bas 26) | **547** (1 % bas 16) |
| même | même | plein écran 2256x1504, vsync | **32,2 FPS** (calé) | 32,2 | 32,1 |
| BOB, Windows | NVIDIA RTX 3070 Laptop, OpenGL 3.3, pilote 617.42 | plein écran, vsync (écran 165 Hz) | **164** | **164** | **165** |
| même | même | fenêtre 1280x720, sans vsync | 6 633 | 4 737 | 2 282 |
| MacBook Pro M5 Max (validation) | Apple M5 Max, OpenGL 4.1 sur Metal | fenêtre 2560x1440 (Retina), vsync 120 Hz, 10 s | **120** | **120** | **120** |
| même | même | sans vsync, 10 s | 2 108 | 1 586 | 1 037 |
| Machine de compilation Linux (Xeon, 8 fils), **sans GPU** | Mesa llvmpipe (rendu logiciel, pire cas) | Xvfb 1280x720, sans vsync | **245** (1 % bas 154) | 46 | 29 |
| même, llvmpipe limité à **2 fils** (CPU modeste simulé) | llvmpipe | 1280x720, sans vsync | **92** (1 % bas 68) | 18 | 13 |
| même, 8 fils | llvmpipe | 1920x1080, sans vsync | **139** (1 % bas 100) | — | — |
| même, 8 fils | llvmpipe | 1280x720, limiteur 60 | **59,4** (médiane 60,0) | — | — |

Mémoire vive du processus (Linux, llvmpipe compris) : **120 Mo** en Basse, **166 Mo** en Haute (M).
Taille sur disque : Windows 3,0 Mo (`Pong3D.exe` 0,7 Mo + `SDL2.dll` 2,2 Mo), Linux 2,9 Mo (M).

### Ce que montrent les mesures

- En **Basse**, même un rendu **100 % logiciel** sans carte graphique tient 60 FPS (92 FPS avec 2 fils CPU en
  720p, 139 FPS en 1080p avec 8 fils). Tout GPU qui offre OpenGL 3.3 est donc largement au-dessus en Basse.
- Sur la Surface, la vsync était **calée à 32 FPS** dans les 3 préréglages alors qu'une image coûte moins de 1 ms
  sans vsync : c'est le pilote ou l'économie d'énergie sur batterie qui saute une synchro sur deux, pas le jeu.
  Correctif ajouté : si la vsync donne moins de 75 % de la fréquence de l'écran alors que l'image est légère, le jeu
  passe à un limiteur logiciel à la fréquence de l'écran. Ce correctif est **validé sur le box (59,4 FPS)** ;
  sur la Surface, voir le rapport TEST SURFACE (la machine s'est déconnectée pendant les essais).
- Sur la Surface sans vsync, Moyenne et Haute ont des **pics** (1 % bas à 26 et 16 FPS) : c'était la première
  version, qui renvoyait tout le décor au GPU à chaque image. Le décor est maintenant envoyé une seule fois.

## 2. Exigences

### Windows (10 ou 11, 64 bits)

| | Minimum (Basse, 60 FPS en 720p à 1080p) | Recommandé (Haute, 60 FPS en 1080p) |
|---|---|---|
| Système | Windows 10 64 bits (E) | Windows 10 / 11 64 bits |
| CPU | x86-64 double cœur 2 GHz, 2012+ (E, d'après llvmpipe 2 fils = 92 FPS) | quatre cœurs, 2017+ (ex. i5-8250U) (E) |
| GPU | **OpenGL 3.3** : Intel HD 4000 / HD 500 / UHD 620, AMD Radeon HD 7000 / Vega 8, NVIDIA GeForce 400 et plus récents (E). Iris Xe : M | Intel Iris Xe (M : 547 FPS moy. sans vsync en Haute, 720p), Vega 8 / UHD 620 en Moyenne (E), GTX 1050 ou mieux (E) |
| API | OpenGL 3.3 core | OpenGL 3.3 core |
| RAM | 2 Go (le jeu en prend environ 150 Mo, M sous Linux) | 4 Go |
| Disque | 10 Mo (M : 3 Mo) | 10 Mo |

Non pris en charge : Intel HD 2000 / 3000 (Sandy Bridge, OpenGL 3.1 seulement sous Windows), pilote « Microsoft
Basic Display » (sans pilote GPU). Le jeu affiche alors un message clair au lieu de planter.

### Linux (x86_64)

| | Minimum | Recommandé |
|---|---|---|
| Distribution | glibc **2.34+** (M, vérifié sur le binaire) : Ubuntu 22.04, Debian 12, Fedora 35 et plus récents | même |
| Affichage | X11 ou Wayland | même |
| GPU / pilote | OpenGL 3.3 : Mesa 20+ (Intel, AMD), pilote NVIDIA ; **même sans GPU** (llvmpipe) la Basse dépasse 60 FPS (M) | Mesa récent ou NVIDIA, GPU comme pour Windows |
| CPU | double cœur x86-64 2 GHz (E) ; 4 cœurs si rendu logiciel | quatre cœurs (E) |
| RAM / disque | 2 Go / 10 Mo (M : 120–166 Mo utilisés, 2,9 Mo) | 4 Go / 10 Mo |

### Mac

| | Version officielle (Swift + Metal) | Port SDL2 / OpenGL (validation) |
|---|---|---|
| Système | macOS 13+ (README du projet) | macOS 11+ (E) |
| Processeur | Apple Silicon (README du projet) | Apple Silicon (M : M5 Max 120 FPS) ou Intel 2012+ (E) |
| API | Metal | OpenGL 4.1 (au-dessus de Metal sur Apple Silicon) |
| RAM / disque | — | 4 Go / 10 Mo (E) |

La version Mac officielle (Metal) n'a pas été mesurée ici : c'est l'intégrateur qui ajoute ses préréglages.

## 3. À confirmer

- UHD 620 et Vega 8 n'étaient pas disponibles : les chiffres pour ces puces sont **estimés** (l'Iris Xe a environ
  2 à 3 fois leur puissance ; en Basse, même le rendu logiciel suffit).
- Surface : refaire la mesure vsync avec la version qui a le limiteur automatique, sur secteur puis sur batterie.
