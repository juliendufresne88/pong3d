# Section 08 — Table aux couleurs du drapeau du lieu

Auteure : La Tannante · 30 nov. 2026 · fichier : `SectionTables.swift` (classe `SectionTables`, id `08-tables`).

## Ce que ça fait
- `recolorTable` : boîte 0 (plateau) = couleur de fond du drapeau, **abaissée de 5 cm** (dessus à y = -0,05) ;
  lignes 1, 10-13 = couleur de contraste (blanc ou marine) ; bandes 2-3 et rails 6-7 = couleur principale ; rails 8-9 = 2e couleur.
  Les buts 4-5 et cadres 14-15 **gardent la couleur des joueurs** (lisibilité).
- `append` : le drapeau est peint sur toute la table en 2 à 27 bandes plates (budget 64), mises en cache par arène.
  Repère : hampe côté caméra trois-quarts (z = +L/2), haut du drapeau côté gauche (x < 0).
  Les couches (0 à 4) ont leur dessus entre -0,045 et -0,005 : **sous** l'ombre de la balle (0,012) et les lignes → pas de z-fighting avec elles.
- API palette : `flagPalette(arenaId) -> [SIMD3<Float>]` (fonction globale, fond puis formes, sans doublon ; vide si arène inconnue). Aussi `setup` branche `PongFlagPalette.provider` (source unique des couleurs, utilisée aussi par 06-phare).
- Priorité ville > province/État > pays.

## Drapeaux (arène → drapeau → couleurs)
| # | Drapeau | Couleurs |
|---|---|---|
| 0 | Ville de New York | bleu, blanc, orange (+ sceau bleu) |
| 1 | Arizona | rayons rouges et jaunes, bleu, étoile cuivre |
| 2 | Californie | blanc, bande rouge, étoile rouge, ours brun, herbe verte |
| 3 | Texas | bleu + étoile blanche, blanc, rouge |
| 4 | Floride | blanc, sautoir rouge, sceau bleu et or |
| 5 | Ville de Chicago | blanc, 2 bandes bleu ciel, 4 étoiles rouges à 6 branches |
| 6 | Massachusetts | blanc, écu bleu, figure or, étoile blanche |
| 7 | Colorado | bleu-blanc-bleu, « C » rouge, disque or |
| 8 | Yucatán (rép. 1841) | vert + 5 étoiles blanches, rouge-blanc-rouge |
| 9 | Jalisco | bleu et or, écu au centre |
| 10-12 | Mexique (CDMX, Nuevo León, Oaxaca : pas de drapeau d'État officiel distinct) | vert, blanc, rouge, aigle stylisé |
| 13 | Russie (Sibérie) | blanc, bleu, rouge |
| 14 | Ville de Moscou | rouge foncé, saint Georges stylisé (blanc, bleu, lance or) |
| 15 | Ville de Saint-Pétersbourg | rouge, ancres blanches croisées, sceptre or |
| 16 | Tatarstan | vert, blanc, rouge |
| 17 | Oblast de Sverdlovsk (stylisé) | blanc, bleu, vert |
| 18 | Québec (fleurdelisé) | bleu, croix blanche, 4 fleurs de lys blanches |
| 19 | Colombie-Britannique | Union Jack, soleil or, vagues bleues et blanches |
| 20 | Ontario | rouge, Union Jack, écu vert/or/croix de Saint-Georges |
| 21 | Alberta | bleu outremer, écu (croix, ciel, montagnes, collines, blé) |
| 22 | Manitoba | rouge, Union Jack, écu vert + bison |
| 23 | Nouvelle-Écosse | blanc, sautoir bleu, écu or + lion rouge |
| 24 | Nouveau-Brunswick | bande rouge + lion or, galère noire sur or, vagues bleues |
| 25 | Saskatchewan | vert et or, écu, lis de Philadelphie |
| 26 | Terre-Neuve-et-Labrador | blanc, triangles bleus, triangles rouges, flèche or |

## Budget mesuré
2 à 27 bandes selon le drapeau (budget 64), 0 instance ajoutée par `recolorTable`. Calcul fait une fois par arène (cache), pas d'allocation Metal.

## Test isolé
`bash test/run-test.sh` (swiftc, /tmp) : 27/27 drapeaux dans le budget, centres sur le plateau, dessus sous y = 0 → **RÉUSSI**.
Build complet vérifié dans la copie `/tmp/pong-latannante` (`swift build -c release --product Pong3D`, lien OK).

## Intégration
1. Copier `SectionTables.swift` dans `macos/Sources/Pong3D/`.
2. Registre : `patch.diff` (même ligne que 02 : `s.append(SectionArenes()); s.append(SectionTables())`).
3. Le crochet `recolorTable` existe déjà dans `Renderer.swift` (tableBoxes).

## Limites
- Drapeaux simplifiés (rectangles, barres, étoiles à 6 branches, octogones) ; armoiries réduites à des formes.
- Pendant le glissement du menu, le drapeau passe d'un coup à l'arène visée (la table ne glisse pas).
- La boîte 0 est descendue de 5 cm visuellement seulement (la physique ne change pas).
- Pas de capture faite : à valider par l'intégrateur (lisibilité de la balle sur les drapeaux clairs : Californie, Texas…; atténuation `dim` = 0,9).

## Licences
100 % procédural. Drapeaux officiels = symboles publics, reproduits de façon stylisée et respectueuse. Aucun actif externe.
