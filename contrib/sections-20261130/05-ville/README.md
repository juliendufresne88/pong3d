# Section 05-ville : la ville futuriste (Pong 3D)

Auteur : Madame Proprette Kosinski, 30 nov. 2026. Livré selon `../CONTRAT.md`.

## Ce que fait la section

Une ville futuriste entoure l'arène, au loin (anneau de 42 à 120 unités autour
du terrain, donc bien au-delà de la salle de 32 × 36 et avant le plan lointain à 300) :

- **48 tours détaillées** sur trois anneaux : immeubles bas devant, moyens au milieu,
  gratte-ciel au fond pour la silhouette. Quatre styles : tour, tour à gradins,
  flèche, toit-terrasse avec aire d'atterrissage lumineuse. Aucune tour ne se
  chevauche ni n'entre dans la salle (c'est vérifié par le test).
- **Fenêtres éclairées** sur la façade tournée vers le terrain, en rangées découpées
  en segments. Chaque segment s'allume et s'éteint à son propre rythme (6 à 16 s).
  Au détail 2, il y a aussi une colonne de fenêtres sur une façade latérale.
- **Néons** : des enseignes verticales au coin des tours, avec un halo additif, et
  des couronnes lumineuses au sommet. Elles prennent les couleurs du thème
  (`accent`, `accent2`, blanc) et pulsent sur la musique (`beat`). Certaines
  grésillent.
- **Balises rouges d'aviation** qui clignotent sur les tours de plus de 34 unités,
  avec une antenne.
- **24 autos volantes en mouvement** : 3 sur 4 suivent des couloirs aériens
  circulaires sur 4 altitudes, en sens alternés ; les autres traversent le ciel en
  ligne droite. Chacune a une carrosserie, une bande néon, des phares blancs, des
  feux arrière rouges et une traînée lumineuse, et elle est orientée dans son sens
  de marche.
- **Monorail** : un anneau de rails sur pylônes à 13 unités de haut, avec une rame
  de 4 voitures qui roule.
- **Hologrammes publicitaires géants** (4 ou 6), translucides, qui tournent et pulsent.
- **Projecteurs** : 4 colonnes de lumière qui balaient le ciel.
- **Sol de la ville** sombre (sous le plancher de la salle, à y = −1,2) avec 8
  avenues lumineuses en étoile.

Tout est **100 % procédural** : aucun fichier, aucune texture, aucun média, aucun
`.metal`. Licence : code original, aucun contenu tiers. Il n'y a donc rien à
reporter dans `assets/LICENCES-textures.txt`.

Le rendu est **déterministe** : la même graine donne la même ville, au bit près.
La graine dépend du thème (`c.world`), donc la ville reste stable quand on fait
défiler les arènes dans le menu (elle entoure toutes les salles, au loin), et elle
prend les couleurs du thème.

## API (fichier unique `SectionVille.swift`)

- `final class SectionVille: PongSection`
  - `id = "05-ville"`
  - `replaces = ["wirecity"]` : coupe `appendWireCity`. La cité fil de fer passait
    à travers les tours (x = ±28, z de −90 à 90).
  - `var detail = 2` : 0 bas, 1 normal, 2 haut.
  - `append(_:_:)` seulement. Il n'y a pas de passe Metal propre, pas de
    `MTLBuffer`, rien dans `setup` : la section remplit les lots partagés
    `opaqueCubes`, `transCubes` et `glow`.
- La partie pure, sans Metal, se trouve entre `// >>> VILLE-GEN` et `// <<< VILLE-GEN` :
  - `VilleGen(seed:params:)` construit la ville : `buildings`, `cars`, et `statics`
    (les instances fixes, calculées une seule fois).
  - `carPose(i, t)` donne la position et la direction de l'auto i au temps t.
  - `emitDynamic(t, beat:into:)` produit les instances qui changent avec le temps
    (fenêtres, néons, balises, autos, rame, hologrammes, projecteurs).
  - `emit(t, beat:)` donne tout d'un coup.
  - `VilleParams` regroupe les couleurs (accent, accent2, façades, fenêtres), le
    nombre de tours (48, au plus 64), le nombre d'autos (24, au plus 40) et le détail.
  - Les noms sont préfixés `Ville…` pour éviter les collisions.

## Intégration

1. Copier `SectionVille.swift` dans `macos/Sources/Pong3D/`.
2. Dans `PongSectionRegistry.make()`, ajouter `s.append(SectionVille())`. L'ordre
   du registre est 04-etoiles, puis 05-ville, puis 06-phare.

`patch.diff` fait exactement ces deux choses : il ajoute une ligne dans
`PongSections.swift` et crée le nouveau fichier. Rien dans `core/`, aucun changement
C, pas d'autre fichier touché. On l'applique depuis `~/Pong3D` avec `patch -p1 < …/patch.diff`
(vérifié sur une copie).

## Budget et coût (mesurés)

| Détail | Instances max par image (mesurées sur 120 s) |
|---|---|
| 0 | 563 |
| 1 | 823 |
| 2, par défaut | **1 601** (le budget du contrat est de 2 500) |

- Au détail 2, sur une image typique : environ 1 336 opaques, 6 translucides et 127 lueurs.
- **CPU** : les instances fixes (sol, tours, rails) sont mises en cache une fois et
  ne sont recalculées que si le thème change. Par image, on ne calcule que la partie
  dynamique, qui coûte moins de 0,05 ms sur ce Mac (`swiftc -O`, 600 images). La
  matrice T·Ry·S est écrite directement, sans tableau intermédiaire, donc sans
  allocation par instance.
- **GPU** : la section n'ajoute aucune passe ni aucun draw call ; ses cubes passent
  dans les lots communs. Le FPS réel est à mesurer par l'intégrateur
  (`captures/fps.txt`), car je n'ai pas lancé le jeu.

## Tests et vérifications

- Lancer `bash test-ville.sh`. Le script extrait la partie VILLE-GEN, la compile
  avec `TestVille.swift` et l'exécute. Les 162 vérifications passent : déterminisme,
  plafonds, budget de 2 500 au détail 2, valeurs finies jusqu'à t = 86 400 s, tours
  hors de la salle et sans chevauchement, autos qui bougent, en l'air, loin du
  terrain et orientées dans leur sens de marche, animation dans le temps, et
  utilisation des trois couches.
- J'ai fait une copie temporaire du projet
  (`/tmp/pong3d-ville-check-20261130-133113`, sans `.build`), j'y ai ajouté la
  section et l'entrée dans le registre, puis j'ai lancé :
  - `make -C core test` : tous les tests sont verts (466 217 vérifications).
  - `swift build -c release --product Pong3D` : la compilation se termine, sans
    aucun avertissement venant de `SectionVille.swift`.

## Limites

- Les lueurs du moteur sont dessinées en sphères additives. Les halos, phares et
  colonnes de lumière sont donc des ellipsoïdes, ce qui est voulu.
- La ville ne suit pas le glissement d'arène (`arenaOffsetX`) : c'est un décor
  lointain commun à toutes les salles. Si on veut une ville par arène, il suffit de
  remplacer la graine par `c.seed`.
- Le jeu n'a pas été lancé (consigne) : il n'y a pas de capture. L'intégrateur peut
  en faire avec `captures/debug-cmd.txt`.
