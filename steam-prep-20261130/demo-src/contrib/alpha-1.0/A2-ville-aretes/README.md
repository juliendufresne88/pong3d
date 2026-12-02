# A2-ville-aretes : section 05-ville v2 (Pong 3D alpha 1.0)

Auteur : Madame Proprette Kosinski, 30 nov. 2026. Demande de Julien (appel de 14 h 06),
relayée par Master-Bait. Cette version remplace la v1 de la section 05-ville
(`contrib/sections-20261130/05-ville/`, laissée intacte).

Il n'y a pas de `CONTRAT.md` propre à `contrib/alpha-1.0/`. J'ai donc suivi
`contrib/sections-20261130/CONTRAT.md` : protocole `PongSection`, nuanceur en
chaîne Swift compilée à l'exécution, budget de 2 500 instances, `ready.txt` créé en dernier.

## (a) Arêtes et côtés des gratte-ciel

Les tours sont dessinées par une passe propre (`drawOpaque`) : un seul draw
instancié, avec un nuanceur compilé dans `setup()` par `makeLibrary(source:)`.

| Élément | Couleur |
|---|---|
| Côtés à l'ombre | **#0b0f18** |
| Faces tournées vers la lumière, toits | **#10141c** (mélange progressif avec #0b0f18 selon l'éclairage) |
| Liseré de lumière le long des arêtes | **#2a3a5c**, teinté à 18 % par `accent2`, d'une intensité de 40 à 80 % : plus marqué en incidence rasante (Fresnel) et en hauteur |
| Fenêtres éteintes | #0e121b |

- Le liseré fait au moins 1 pixel (largeur calculée avec `fwidth`) et suit les
  arêtes verticales et les arêtes du haut, mais pas l'arête du bas des façades.
- Le brouillard est atténué sur les tours (55 % de l'effet, à 0,35 × la densité)
  pour que les silhouettes restent lisibles sans casser l'ambiance. Les fenêtres
  et le liseré percent le brouillard.
- Une capture hors écran (le jeu n'a pas été lancé) se trouve ici :
  `captures/ameliorations-20261130/A2-ville-aretes-hors-ecran-v1.png`.

## (b) Densité de détail : avant et après

Mesures faites par le test, graine 7, au détail 2.

| Élément | v1 (05-ville) | v2 (A2) | Facteur |
|---|---|---|---|
| Tours | 48 (3 anneaux) | **96** (4 anneaux, 5 silhouettes) | × 2 |
| Boîtes de géométrie (corps, gradins, flèches, jumelles et passerelles, socles, équipements de toit, mâts, monorail) | 174 | **837** | × 4,8 |
| Fenêtres | 1 501 segments, dont 1 181 allumés au maximum | **79 592** fenêtres individuelles (nuanceur), dont 30 à 62 % allumées par tour, qui s'allument et s'éteignent au fil du temps | × 50 |
| Antennes et mâts | 22 | **212** (1 à 3 par tour, avec traverses, et une balise rouge clignotante sur les grands) | × 9,6 |
| Autos volantes | 24 (5 boîtes chacune) | **48** (6 boîtes chacune, avec une verrière en plus) | × 2 |
| Néons | enseigne verticale et couronne | en plus : bandeaux de façade et écrans publicitaires translucides ; 16 avenues lumineuses (v1 : 8) | |
| Niveaux de détail | `detail` 0 à 2 | `detail` 0 à 2 côté CPU, plus un **LOD par pixel** dans le nuanceur : sous environ 3 px, chaque fenêtre passe à la teinte moyenne de la façade (pas de scintillement au loin), et le liseré garde toujours au moins 1 px | |

## Budget d'instances par image (60 FPS)

| Poste | v1 | v2 (détail 2) | Limite |
|---|---|---|---|
| Lot commun (tampon partagé de 16 384) | 1 601 | **716 au maximum** | 2 500 (contrat) |
| Passe propre « tours » | aucune | **837 boîtes**, 1 draw, environ 10 000 triangles | tampon propre de 4 096 |

**Justification du changement.** Le contrat permet une passe propre
(« facultative » pour la section 05). Les tours n'y consomment rien du tampon
commun : la v2 utilise moins de la moitié du budget du lot commun, contre 64 %
pour la v1. Les trois tampons de la passe sont alloués une seule fois dans
`setup()`. On n'écrit dedans que lorsque la ville est reconstruite (changement de
thème), en tournant sur les trois, pour ne jamais écrire dans un tampon que le GPU
lit encore. Il n'y a ni allocation ni écriture par image.

**Coût mesuré sur ce Mac.** Passe des tours rendue hors écran en 1600 × 900 :
**0,17 ms GPU (médiane sur 30 images)**. La première image, avec la compilation à
froid, monte jusqu'à environ 3 ms. La partie CPU par image coûte moins de 0,01 ms.
Le FPS du jeu complet reste à mesurer par l'intégrateur (`captures/fps.txt`).

**Repli.** Si le nuanceur était refusé, les silhouettes passent dans le lot commun,
en #10141c, sans fenêtres ni liseré. On reste alors sous 2 500 (837 + 716), et un
filet coupe tout ce qui dépasserait 2 500.

## API (fichier unique `SectionVille.swift`, remplace celui des sources)

- `final class SectionVille: PongSection` : `id = "05-ville"`, `replaces = ["wirecity"]`,
  `var detail = 2`. Elle implémente `setup`, `append` et `drawOpaque`.
- Partie testable seule, entre `// >>> VILLE-GEN` et `// <<< VILLE-GEN` :
  - `VilleGen(seed:params:)`, qui donne `buildings`, `boxes` (la passe des tours),
    `statics`, `beacons` et `cars`.
  - `carPose(i, t)`, `emitDynamic(t, beat:into:)`, `emit(t, beat:)`.
  - `windowCount` et `antennaCount`.
  - `VilleNuit` : les couleurs de nuit.
  - `VilleTowerPass.shaderSrc` et `VilleTowerPass.makePipeline(device:color:depth:)`.
  - `VilleTowerGPU` (112 octets, identique à `VTInst` dans le nuanceur).
- La graine dépend du thème (`c.world`) : la ville reste stable quand on change
  d'arène. Les néons prennent `accent` et `accent2`.

## Intégration

Depuis `~/Pong3D` : `patch -p1 < contrib/alpha-1.0/A2-ville-aretes/patch.diff`.
Le patch remplace seulement `macos/Sources/Pong3D/SectionVille.swift`. Le nom de
la classe et l'entrée du registre ne changent pas, donc rien d'autre n'est à
toucher : aucun fichier C, aucun autre fichier Swift.

## Vérifications

J'ai fait une copie fraîche de `~/Pong3D` (sans `.build`) dans
`/tmp/pong3d-a2-check-20261130-141259` et j'y ai appliqué le patch, qui passe proprement. Résultats :

- `make -C core test` : **tous les tests sont verts (574 720 vérifications)**.
- `swift build -c release --product Pong3D` : **la compilation se termine**, sans
  aucun avertissement venant de `SectionVille.swift`.
- `bash test-ville-v2.sh` : **OK, 170 vérifications**. Le test couvre :
  - le déterminisme et les plafonds ;
  - les couleurs exactes (#0b0f18, #10141c, #2a3a5c), identiques dans le nuanceur ;
  - le budget de 2 500 ;
  - les tours hors de la salle et sans chevauchement ;
  - les autos qui bougent, orientées dans leur sens de marche ;
  - la taille de `VilleTowerGPU` (112 octets) ;
  - la **compilation du nuanceur et du pipeline Metal**, le rendu hors écran, le temps
    GPU et l'écriture du PNG.

Tout est procédural : aucun fichier, aucune texture, aucun média. C'est du code
original, sans contenu tiers.
