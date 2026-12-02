# Section 4 — Ciel étoilé

Ciel procédural plein écran pour Pong 3D : étoiles petites et détaillées,
tailles et couleurs variées, scintillement, voie lactée avec nuages et
poussière. Aucune texture, aucun asset tiers.

## Principe

Une seule passe Metal (`drawSky`), triangle plein écran, mélange **additif**.
Les nuanceurs sont une chaîne Swift compilée dans `setup` avec
`device.makeLibrary(source:)` (SwiftPM ne compile pas de `.metal` ici).

Le rayon monde de chaque pixel est reconstitué avec l’inverse de
`viewProj`, donc le ciel est ancré dans le monde (il suit la caméra) et
tourne très lentement (rotation sidérale). Les étoiles sont des **disques
gaussiens** sur une grille cubemap, pas des pixels carrés :

- couche dense et minuscule (cellules 110, seuil 0,84) ;
- couche moyenne (48, 0,915), températures orangé–jaune–blanc–bleu ;
- rares étoiles brillantes (18, 0,957) avec un halo doux et d’infimes
  aigrettes de diffraction (pas des croix épaisses) ;
- surdensité le long de la bande galactique.

La voie lactée est un plan incliné : bruit fBm (5 octaves) pour les
nuages, les lanes de poussière et une légère teinte d’accent du thème.

## Remplace

`replaces = ["stars"]` — coupe les ~3 200 instances aplaties d’`appendStars`
(et leurs croix). Le fond thématique `bgPS` (`skybg`) **n’est pas** remplacé :
néon, plage, rétro et disco gardent leur décor ; le ciel s’ajoute par-dessus.

## Budget

- **0 instance** par image (en dessous du plafond de 300, ou « 1 passe
  plein écran », option préférée du contrat).
- Tampon `EtoilesFrame` alloué une fois dans `setup`, réécrit chaque image
  (pas d’allocation Metal par image, pas de `print`, pas de fichier).
- Coût : une passe plein écran, 3×3 voisinage × 4 couches + fBm 5 octaves.
  Viser largement sous 10 ms/image sur ce Mac ; la mesure FPS après
  intégration va dans `captures/fps.txt`.

## Intensité selon le monde

| Monde | Facteur | Motif |
|---|---|---|
| Espace (1) | 1,00 | ciel principal |
| Néon (0) | 0,68 | visible autour de la grille |
| Rétro (3) | 0,52 | étoiles rondes, pas le damier du fond |
| Disco (4) | 0,48 | ne pas écraser les projecteurs |
| Plage (2) | 0,38 | juste un peu au-dessus du coucher de soleil |

Réglage : `etoilesForce` dans `SectionEtoiles.swift`. Autres curseurs dans
le nuanceur : largeur de bande `0.13`, intensité de la voie lactée `0.22`,
`sig` des disques, `thresh` des couches, vitesse sidérale `0.0035`.

## Intégration

1. Copier `SectionEtoiles.swift` dans `macos/Sources/Pong3D/`.
2. Dans `PongSectionRegistry.make()`, ajouter `s.append(SectionEtoiles())`.
   Voir `patch.diff` (un seul fichier touché).
3. Compiler avec `build-wip.sh` (intégrateur) ou, sur une **copie** :
   `swift build -c release --product Pong3D`.
4. Vérifier : au lancement, stderr doit contenir `Section 04-etoiles branchée`.
   Captures via `captures/debug-cmd.txt` (`play`, `arena N`, thèmes dans le menu).

Si `setup` échoue (Metal), la section est ignorée et l’ancien `appendStars`
reste en service.

## Licence

Code original de cette section, procédural, sans texture. Aucun contenu
tiers. Libre de droits pour l’intégration dans Pong 3D (équivalent CC0
pour ce livrable). Les fonctions de hachage sont des recettes numériques
courantes, pas un asset.

## Limites

- Le fond `bgPS` du monde Espace dessine encore ses trois couches
  d’étoiles grossières : elles se superposent à cette section (plus dense,
  pas un doublon identique). Les retirer exigerait de remplacer `skybg`
  et de refaire tous les thèmes — hors périmètre.
- Les lanes de poussière n’assombrissent pas le fond (mélange additif) :
  elles apparaissent comme des zones moins lumineuses de la bande.
- Pas de catalogue d’étoiles réel : le ciel est entièrement inventé.
