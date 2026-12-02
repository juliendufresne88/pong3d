# A5-ciel-espace-x2 : ciel et fond Espace ×2 (Pong 3D alpha 1.0)

Auteur : Mardàmanger, 30 nov. 2026. Demande de Julien (appel de 14 h 06, confirmation
écrite t167s613, puis feu vert textures de Master-Bait). Cette version **remplace**
la section 04-etoiles pour l’alpha 1.0 (`contrib/sections-20261130/04-etoiles/`
reste intacte).

Il n’y a pas de `CONTRAT.md` propre à `contrib/alpha-1.0/`. Le livrable suit
`contrib/sections-20261130/CONTRAT.md` : protocole `PongSection`, nuanceurs en
chaîne Swift compilée à l’exécution, une passe plein écran, `ready.txt` créé en dernier.

## Ce que ça fait

Une passe Metal (`drawSky`), triangle plein écran, zéro instance.

- **Monde Espace** : passe **opaque** qui recouvre entièrement `bgPS` (la planète
  grossière et les trois couches d’étoiles grossières disparaissent). Fond spatial
  détaillé, nébuleuses, étoiles à plusieurs profondeurs, planète proche.
- **Autres mondes** : passe **additive**, comme 04. Le décor thématique de `bgPS`
  (néon, plage, rétro, disco) est conservé. Les étoiles sont simplement plus
  précises.

Le ciel reste ancré dans le monde (rayon reconstruit avec l’inverse de `viewProj`).

## Gain de précision (par rapport à 04 + bgPS Espace)

| Élément | Avant (04 + bgPS Espace) | A5 | Facteur |
|---|---|---|---|
| Couches d’étoiles | 4 (110 / 48 / 18 / 150 sur la voie lactée) + 3 couches grossières 2D de `bgPS` (déjà atténuées à 10 %) | **6** couches gaussiennes, trois profondeurs (lointain, milieu, proche) | × 1,5 de couches utiles, plus de densité au loin (220 et 80 cellules) |
| Parallaxe | aucune (une seule rotation sidérale) | trois vitesses sidérales (0,002 / 0,0035 / 0,0055) et un décalage lié à la caméra sur la couche proche | nouveau |
| Nébuleuses | un `sin` unique, intensité 0,18 | **deux lobes** en fBm 4 octaves avec *domain warping*, teintes du thème | nettement plus détaillé |
| Voie lactée | fBm 5 octaves, intensité 0,22 | même structure, un peu plus présente (0,28) en Espace | comparable, un peu plus riche |
| Planète | disque plat éclairé, rayon écran 0,17, sans texture | **sphère tracée par rayon**, terminateur jour/nuit, lumières de nuit, nuages, atmosphère au limbe (même idiom que `PlanetTravel`) | qualitativement autre chose |
| Textures planète | aucune | Terre 2k + lumières de nuit 2k (NASA, domaine public), nuages procéduraux | nouveau |

Les étoiles restent des **disques gaussiens** (pas des pixels carrés), avec aigrettes
discrètes sur les plus brillantes de la couche proche.

## Planète (accord avec le globe de transition)

Le nuanceur reprend le style de `PlanetTravel.swift` :

- échantillonnage équirectangulaire de la même carte « Whole world – land and oceans »
  (NASA / Visible Earth), déjà utilisée par le globe en `assets/planete/terre-3840.jpg` ;
- océans plus spéculaires, terminateur doux, lumières de nuit sur la face sombre ;
- nuages fBm qui dérivent (même recettes et couleurs d’atmosphère :
  liseré `#4c8cff` environ, halo autour du disque) ;
- repli procédural continents / villes si une texture est absente (`is_null_texture`).

Elle est placée comme un compagnon proche : à environ 48 unités devant la caméra,
légèrement à droite et au-dessus (rayon 13), pour rester lisible dans le cadrage
trois-quarts tout en gardant un volume 3D (éclairages, limbe). Ce n’est plus un
disque collé à l’écran comme `bgPS`.

`TextureLibrary` (API de l’intégrateur) ne sert que les matériaux PBR de
`assets/textures-cc0`. Ces cartes équirectangulaires n’y rentrent pas : elles sont
chargées à part avec le même `MTKTextureLoader`, et un repli procédural est prévu.

## Remplace

`replaces = ["stars"]` — coupe les ~3 200 instances d’`appendStars`.

**Ne remplace pas `skybg`**, pour ne pas effacer les fonds néon / plage / rétro / disco.
En monde Espace seulement, la passe opaque recouvre `bgPS` pixel par pixel.

Le `patch.diff` remplace `SectionEtoiles()` par `SectionCielEspace()` dans le registre.
Ne pas laisser les deux sections actives : en Espace, A5 recouvrirait le ciel de 04 ;
ailleurs, les étoiles se cumuleraient.

## Budget

- **0 instance** par image (une passe plein écran, option préférée du contrat pour 04).
- Tampon `CielFrame` et pipelines alloués une fois dans `setup`, réécrits chaque image
  (pas d’allocation Metal par image, pas de `print`, pas de lecture de fichier par image).
- Coût : une passe plein écran, 3×3 voisinage × 6 couches, fBm 4 octaves (voie lactée +
  deux nébuleuses + nuages de la planète), une intersection de sphère et au plus deux
  lectures de texture. Viser largement sous 10 ms/image sur ce Mac, 60 FPS
  (`preferredFramesPerSecond = 60`). La mesure FPS du jeu complet va dans
  `captures/fps.txt` (intégrateur).
- Estimation : environ 1,5× à 2× le nuanceur de 04, mais on économise le travail
  utile de `bgPS` en Espace (recouvert) et on n’ajoute pas de seconde passe.

## Intensité selon le monde

| Monde | Facteur | Motif |
|---|---|---|
| Espace (1) | 1,00 | ciel et planète principaux (passe opaque) |
| Néon (0) | 0,68 | visible autour de la grille |
| Rétro (3) | 0,52 | étoiles rondes, pas le damier du fond |
| Disco (4) | 0,48 | ne pas écraser les projecteurs |
| Plage (2) | 0,38 | juste un peu au-dessus du coucher de soleil |

## Textures

Uniquement dans ce dossier, sous `textures/` (rien n’est écrit dans `~/Pong3D/assets/`
ni dans `assets/textures-cc0/LICENSES.md`). Détail source / URL / licence :
`LICENSES.md`.

| Fichier | Rôle | Taille |
|---|---|---|
| `textures/terre-2048.jpg` | surface terrestre (même carte que le globe) | 2048×1024 |
| `textures/lumieres-nuit-2048.jpg` | lumières de nuit (Black Marble / Earth at Night 2012) | 2048×1024 |

Les nuages de la planète sont procéduraux : le fichier officiel NASA
`cloud_combined_2048.jpg` (Visible Earth 57747) n’a pas pu être téléchargé
(`eoimages.gsfc.nasa.gov` refuse la connexion TLS depuis ce Mac) et n’est pas
présent sous ce nom sur Wikimedia Commons.

### Après validation de Julien, l’intégrateur peut copier

```
contrib/alpha-1.0/A5-ciel-espace-x2/textures/terre-2048.jpg
    → assets/planete/terre-2048.jpg   (ne pas écraser terre-3840.jpg)
contrib/alpha-1.0/A5-ciel-espace-x2/textures/lumieres-nuit-2048.jpg
    → assets/planete/lumieres-nuit-2048.jpg
```

et reporter `LICENSES.md` dans le registre d’assets du projet. La section cherche,
dans l’ordre : ressources du bundle (`A5-ciel-espace/` ou `planete/`), ce dossier
de livraison, puis `assets/planete/` en lecture seule.

## Intégration

1. Copier `SectionCielEspace.swift` dans `macos/Sources/Pong3D/`.
2. Appliquer `patch.diff` (un seul fichier touché : `PongSections.swift`), ou
   remplacer `s.append(SectionEtoiles())` par `s.append(SectionCielEspace())`.
3. Compiler avec `build-wip.sh` (intégrateur) ou, sur une **copie** :
   `swift build -c release --product Pong3D`.
4. Vérifier : au lancement, stderr doit contenir `Section A5-ciel-espace branchée`.
   Monde Espace + `play` via `captures/debug-cmd.txt`.

Si `setup` échoue (Metal), la section est ignorée et l’ancien `appendStars` reste
en service. Si les textures manquent, la planète reste visible (continents et
villes procéduraux, comme le globe de transition).

## Licence du code

Code original de cette section. Libre de droits pour l’intégration dans Pong 3D
(équivalent CC0 pour ce livrable). Les fonctions de hachage sont des recettes
numériques courantes. Les textures tierces sont documentées dans `LICENSES.md`.

## Limites

- Les nuages de la planète sont procéduraux (voir plus haut), pas une carte NASA.
- La planète suit un décalage fixe par rapport à la caméra (compagnon proche
  toujours cadré à droite) : ce n’est pas une position inertielle dans le monde.
- Pas de catalogue d’étoiles réel : le ciel reste inventé.
- `skybg` n’est pas remplacé globalement, volontairement.
