# A2-ville-aretes / v3-textures : section 05-ville v3, vraies textures (Pong 3D alpha 1.0)

Auteur : Madame Proprette Kosinski, 30 nov. 2026. Demande de Julien, relayée par
Master-Bait. Cette version remplace la v2 (A2), qui reste intacte dans
`../SectionVille.swift`.

## Ce qui change par rapport à la v2

Les gratte-ciel reçoivent de **vraies textures CC0** : verre, béton, métal,
façades, asphalte et grille. Elles viennent de la bibliothèque de l'intégrateur,
`TextureLibrary.material("nom")`, qui lit `assets/textures-cc0`. Tout le reste de
la v2 est conservé : silhouettes, densité, budget, arêtes et liseré.

- **API utilisée** : `TextureLibrary.configure(device:)`, puis
  `TextureLibrary.material(nom)` pour chacun des 7 matériaux. L'appel à
  `configure` est idempotent : il ne fait rien si le Renderer l'a déjà fait.
  J'utilise `albedo` et `normal` ; `rough` et `ao` ne servent pas.
- **Repli** : si la bibliothèque ou un matériau manque (la bibliothèque renvoie
  alors `source == "procédural"`), la couche reçoit un **matériau procédural**
  adapté à son type (meneaux, joints de coffrage, tôle brossée, carreaux,
  asphalte, grille). Une normale absente est remplacée par une normale plate.
  Si les tableaux ou le nuanceur échouent, on revient au repli de la v2 :
  silhouettes dans le lot commun.
- **Regroupement en tableaux (exigence 60 FPS)** : au `setup()`, une seule fois,
  les 7 textures sont recopiées par le GPU dans **deux `texture2d_array` mipmappées** :
  albédo 7 × 1024², 11 niveaux, et normales 7 × 512², 10 niveaux, en RGBA8, soit
  48,9 Mo au total.
  - On garde **un seul draw** et seulement 2 lectures de texture par pixel.
  - L'échantillonneur est trilinéaire, anisotrope × 8.
  - La construction prend 9 à 72 ms, une seule fois. Il n'y a aucune allocation
    par image.
- **Lisibilité du quasi-noir** :
  - La texture *module* la couleur de nuit de la v2 (#0b0f18 à l'ombre, #10141c
    côté lumière) selon sa luminance, plus 30 % de sa teinte et un relief tiré de
    la normale.
  - La couleur des faces est **plafonnée à #1d2330**, donc le liseré d'arêtes
    **#2a3a5c**, dessiné après, reste nettement au-dessus. Le test vérifie que le
    bleu du liseré dépasse 1,8 fois le plafond.
  - Le verre ajoute un reflet discret du ciel, plus fort en incidence rasante.
  - Les fenêtres procédurales et leur LOD sont inchangés.

## Matériaux utilisés

Tous sont déjà présents dans `assets/textures-cc0`, téléchargés par l'intégrateur.
Licence **CC0 1.0** ; les crédits viennent de `index.json`.

| Couche | Usage | Matériau | Source | Auteur(s) | Tuile |
|---|---|---|---|---|---|
| 0 verre | 40 % des corps de tours, passerelles | `facade-verre` : Facade001 | ambientCG, https://ambientcg.com/view?id=Facade001 | ambientCG (Lennart Demes) | 6 u |
| 1 béton | 20 % des corps, socles, pylônes | `beton-brosse` : Brushed Concrete | Poly Haven, https://polyhaven.com/a/brushed_concrete | Dario Barresi, Dimitrios Savva | 4 u |
| 2 métal | équipements de toit, mâts, flèches | `metal-plaque` : Metal Plate | Poly Haven, https://polyhaven.com/a/metal_plate | Rob Tuytel | 3 u |
| 3 façade | 25 % des corps | `facade-carreaux` : Rectangular Facade Tiles | Poly Haven, https://polyhaven.com/a/rectangular_facade_tiles | Charlotte Baglioni | 8 u |
| 4 façade 2 | 15 % des corps | `facade-carreaux-2` : Rectangular Facade Tiles 02 | Poly Haven, https://polyhaven.com/a/rectangular_facade_tiles_02 | Charlotte Baglioni | 8 u |
| 5 asphalte | sol de la ville | `asphalte` : Asphalt 02 | Poly Haven, https://polyhaven.com/a/asphalt_02 | Rob Tuytel | 10 u |
| 6 grille | rails du monorail, climatiseurs | `metal-grille` : Metal Grate Rusty | Poly Haven, https://polyhaven.com/a/metal_grate_rusty | Rob Tuytel, Dimitrios Savva | 2,5 u |

**Je n'ai rien téléchargé ni rien écrit dans `assets/textures-cc0/` ni dans
`LICENSES.md`** (changement de plan de Master-Bait). Les matériaux voulus sont
listés dans `../textures-wishlist.txt` (nouveau fichier), au format de
`fetch.py` : `nom source:id usage`. Ce chemin est déjà lu par `fetch.py`. Pour
`TextureLibrary.loadAliases`, ce n'est pas nécessaire, car j'appelle les noms
exacts des dossiers.

## Coût

- **GPU** : passe des tours rendue hors écran en 1600 × 900, 860 boîtes, toutes
  les textures réelles chargées : **0,18 à 0,23 ms en médiane**, contre 0,17 ms en v2.
  La première image (compilation à froid) prend environ 4 ms.
- **Mémoire GPU** : 48,9 Mo, une fois. Si l'intégrateur veut descendre, on peut
  passer l'albédo à 512 (environ 15 Mo au total) en changeant
  `VilleMat.albedoSize`, ou compresser en ASTC/BC.
- **Instances** : comme en v2, 716 au maximum dans le lot commun (budget 2 500)
  et 837 boîtes dans la passe propre.
- **CPU par image** : inchangé, moins de 0,01 ms.

## Intégration

Depuis `~/Pong3D` : `patch -p1 < contrib/alpha-1.0/A2-ville-aretes/v3-textures/patch.diff`.
Le patch remplace seulement `macos/Sources/Pong3D/SectionVille.swift`, en partant
de la v2 actuellement intégrée. La classe s'appelle toujours `SectionVille` et le
registre ne change pas.

Il dépend de `macos/Sources/Pong3D/TextureLibrary.swift`, déjà présent dans les
sources. Aucun bouchon n'a donc été nécessaire, ni dans la copie `/tmp`, ni dans
les sources.

## Vérifications

J'ai fait une copie fraîche de `~/Pong3D` (sans `.build`, `captures` ni textures)
dans `/tmp/pong3d-a2v3-check-20261130-142125` et j'y ai appliqué le patch. Résultats :

- `make -C core test` : **tous les tests sont verts (574 720 vérifications)**.
- `swift build -c release --product Pong3D` : **la compilation se termine**, sans
  aucun avertissement venant de `SectionVille.swift`.
- `bash test-ville-v3.sh` : **OK, 183 vérifications**. En plus de ce que couvrait
  la v2, le test vérifie :
  - la couche de matériau de chaque boîte (les 7 sont utilisées) ;
  - la transmission du matériau et de la tuile au GPU ;
  - le plafond #1d2330, nettement sous le liseré ;
  - les tableaux (7 couches ; 1K avec 11 mipmaps ; 512 avec 10 mipmaps) ;
  - le repli 100 % procédural ;
  - la compilation du nuanceur, le rendu hors écran et le temps GPU.

Captures hors écran (nouveaux fichiers dans `captures/ameliorations-20261130/`) :

- `A2-v3-textures-large-v2.png` : vue d'ensemble ;
- `A2-v3-textures-gros-plan-v2.png` : gros plan avec les textures CC0 ;
- `A2-v3-textures-gros-plan-procedural-v2.png` : le même gros plan avec le repli.

Les fichiers `-v1` correspondent à un premier réglage, moins contrasté.

Le jeu n'a pas été lancé, et le FPS du jeu complet est à mesurer par l'intégrateur.
