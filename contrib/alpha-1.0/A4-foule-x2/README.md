# A4 — Foule « x2 » — Pong 3D alpha 1.0

Auteur : Mousse de nombril. Livré le 30 nov. 2026, heure de Toronto (UTC-5).
Remplace la livraison `contrib/sections-20261130/03-foule` et le `SectionFoule.swift` actuellement
intégré (non modifié ici). **Même classe** (`SectionFoule`), même `id` (`03-foule`), même
`replaces = ["crowd"]`. Tout est procédural (aucune texture, aucun média) : rien à ajouter
dans `assets/LICENCES-textures.txt`.

Pas de `CONTRAT.md` dans `contrib/alpha-1.0/` au moment de la livraison : on reprend le contrat
`sections-20261130` et les conventions de A3 (`.swift`, README, `patch.diff`, `ready.txt`, `DONE.txt`,
tests dans une copie sous `/tmp`).

## Fichiers

- `SectionFoule.swift` — source à copier dans `macos/Sources/Pong3D/SectionFoule.swift`
- `patch.diff` — diff unifié de la `SectionFoule.swift` actuelle vers cette version x2
  (un seul fichier, registre inchangé : `s.append(SectionFoule())` est déjà là)
- `README.md`, `DONE.txt`, `ready.txt` (écrit en dernier)

## Intégration

Copier `SectionFoule.swift` par-dessus `macos/Sources/Pong3D/SectionFoule.swift`, ou depuis la racine
du projet : `patch -p1 -d ~/Pong3D < patch.diff` (après `--dry-run`). Ne pas lancer `macos/build.sh`.

## crowdSupport (couleurs des camps)

L'interface C + Swift est déjà en place et a été lue en l'état (30 nov. 14 h 10) :

- `PongCrowdSupport.input/compute` → `PgCrowdIn` / `PgCrowdOut` (`share_l`, `base_l`, `intensity`, `popularity`)
- `pg_crowd_fan_side(seed, index, base_l)` : allégeance figée de chaque spectateur
- `inp.discipline` = `pg_crowd_discipline_for_model(PG_OPT_PADDLE_MODEL)` (hôte + discipline)
- `inp.arena_l` / `arena_r` : salles des deux camps (tournoi si `PongCrowdSupport.active`, sinon personnages)
- Couleurs de camp : `PongFlagPalette.colors(arena_l/r)` (couleur la plus saturée, évite le blanc)
- Couleur « hôte » : même palette sur `c.arena` (pays / région de la salle), pour écharpes, tuques, confettis
- Maillots : proportion liée à `popularity` ; le reste est en vêtement casual, avec trim hôte ou de camp
- Ferveur de fond : `intensity` (plus faible hors `PLAY`)
- Repli si une salle de camp vaut −1 : `accent` / `accent2` du thème. Si les deux camps sont trop proches, le camp droit est inversé.

Hypothèse documentée : l'intégrateur peut encore raffiner le lien « pays hôte + discipline » en amont
(`PongCrowdSupport.input`) ; cette section consomme l'interface déjà publiée, sans nouveau champ C.

## Détail, LOD, triangles

Maillages partagés (inchangés) : cube = **12 triangles** (36 sommets) ; sphère 16×24 = **768 triangles**
(2304 sommets). Le « plus de polygones » vient surtout du **nombre de pièces instanciées** et, de près,
d'une seconde sphère possible (cheveux volumineux). De loin, la tête devient un cube : beaucoup moins
de triangles qu'avant, ce qui aide le 60 FPS.

### Avant (03-foule / fichier intégré)

Le « LOD » suivait le **numéro de rangée**, pas la distance caméra. La tête était **toujours une sphère**.

| Niveau (rangée) | Pièces typiques | Instances typiques (max) | Triangles typiques |
|---|---|---|---|
| « proche » (r 0–2) | 2 jambes, torse, 2 bras, 1 sphère, éventuellement chapeau / drapeau / pancarte / écharpe | 7 (max 13) | 1×768 + 6×12 ≈ **840** (max ≈ 912) |
| « loin » (r 3–4) | torse + sphère + éventuellement chapeau | 2–3 | **780–792** |

Environ **204** spectateurs. Budget d'instances : 2500. Presque tout le monde payait 768 triangles de tête,
même au fond.

### Après (alpha 1.0 x2)

LOD selon la **distance à la caméra** (3 niveaux) : &lt; 13 m → 0, &lt; 22 m → 1, sinon 2.
**16** silhouettes (8 auparavant), **9** coiffures, **5** coiffes (casquette, visière, tuque, casque audio, aucune),
lunettes, écharpe à pan, drapeaux bicolores, pancartes avec hampe, doigt en mousse, pompons.
Jambes en deux segments + pieds, bras en trois segments, cou, bande de maillot, en LOD 0.

| LOD | Pièces typiques | Instances typiques (max) | Triangles typiques |
|---|---|---|---|
| 0 près | pieds, tibias, cuisses, torse, bande, cou, sphère, cheveux, 2× (bras+avant-bras+main), accessoires | **16–18** (max ~24) | 1×768 + 16×12 ≈ **960** ; +1 sphère (cheveux volume) ≈ **1728** |
| 1 moyen | 2 jambes, torse, 2 bras, tête cube, cheveux/chapeau, 1 accessoire | **8–10** | **96–120** (plus de sphère) |
| 2 loin | torse + tête cube + éventuellement chapeau | **2–4** | **24–48** |

Environ **239** spectateurs (gradins un peu plus serrés, mêmes 5 rangées / même hall 32×36).
Budget d'instances de la section : **7000** (plafond commun 16 384). Charge typique estimée
selon la caméra : environ **2 500–4 500** instances, soit plus du double des ~1 200–1 500 d'avant,
en restant loin du plafond.

Animations : délai par personne (hash + rangée + côté du but), puis enchaînement (saut → applaudissements
ou bras ou drapeau). Les fans du camp qui marque exultent (part `share_l`) ; les autres baissent la tête,
puis un clap lent. Ola et beat conservés. Confettis (40) aux couleurs du camp / de l'hôte.

## Performance

- Liste des spectateurs reconstruite seulement si l'arène ou la graine change.
- Aucune allocation `MTLBuffer`, aucun fichier, aucun `print` par image.
- Instancing uniquement, lots déjà utilisés (`opaqueCubes`, `litSpheres`, `glow`).
- Les sphères (768 tri) sont réservées au LOD 0 : le fond de salle est beaucoup plus léger qu'avant.
- Objectif 60 FPS respecté par ce plafond et ce LOD ; la mesure FPS reste à l'intégrateur
  (`captures/fps.txt`).

## Tests

Voir `DONE.txt`. Copie isolée sous `/tmp` : `make -C core test`, `swift build -c release --product Pong3D`.
Jeu non lancé.
