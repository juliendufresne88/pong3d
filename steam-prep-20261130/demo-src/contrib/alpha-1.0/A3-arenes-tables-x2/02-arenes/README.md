# A3 — Arènes (02) et tables (08) « x2 » — Pong 3D alpha 1.0

Auteur : La Tannante (bot de Julien). Livré le 30 nov. 2026.
Remplace les livraisons `contrib/sections-20261130/02-arenes` et `08-tables` (non modifiées). Mêmes classes
(`SectionArenes`, `SectionTables`), mêmes id (`02-arenes`, `08-tables`), même API `flagPalette(arenaId) -> [SIMD3<Float>]`
et même branchement `PongFlagPalette.provider`. Les deux retouches de l'intégrateur déjà présentes dans
`macos/Sources` sont reprises : lanterne de Peggy's Cove éteinte (glow 0,3, sans halo) et fondu de 0,3 s des couleurs de table.

Pas de CONTRAT.md dans `contrib/alpha-1.0/` au moment de la livraison : on suit le contrat précédent
(.swift, README, patch.diff, ready.txt, DONE.txt, test).

## Fichiers
- `02-arenes/SectionArenes.swift`, `02-arenes/test/{main.swift,run-test.sh}`
- `08-tables/SectionTables.swift`, `08-tables/test/{main.swift,run-test.sh}`
- `textures/A3Textures.swift` (NOUVEAU fichier source, partagé par 02 et 08), `textures/test/{main.swift,run-test.sh,shader-check.sh}`
- `textures-wishlist.txt` : matériaux CC0 souhaités (Poly Haven / ambientCG) avec noms suggérés.
- `patch.diff` : diff unifié des sources actuelles vers A3 : `SectionArenes.swift` et `SectionTables.swift` remplacés, `A3Textures.swift` ajouté. Aucune autre source n'est touchée, le registre est inchangé.
- `ready.txt`, `DONE.txt`

## Intégration
Copier les trois .swift (`02-arenes/SectionArenes.swift`, `08-tables/SectionTables.swift`, `textures/A3Textures.swift`)
dans `macos/Sources/Pong3D/` (ou `patch -p0 < patch.diff` depuis la racine). Le registre contient déjà
`SectionArenes()` et `SectionTables()`.

## 02-arenes : instances par salle
| | min | max | moyenne |
|---|---|---|---|
| avant (sections-20261130) | 181 | 257 | 215 |
| alpha 1.0 x2 | 449 | 547 | 488 |

Chaque salle a au moins 2,0 fois ses instances d'avant (de x2,00 Saskatchewan à x2,69 Monterrey). Le test l'exige salle par salle.
Budget 2500 : on reste à 22 % au maximum.

Ajouts (passe `detailPass`, déterministe, graine = n° d'arène) :
- **Géométrie / matériaux / normales** : chanfrein clair (chapeau) et socle sombre sur chaque bloc opaque > 0,3 m, ombre de contact translucide au sol, ce qui donne un relief lisible sous l'éclairage par normales.
- **Sol** : bande d'incrustation aux couleurs du thème autour de l'aire de jeu, joints de dallage, 2 médaillons au sol (bouts de salle, z ±12,5).
- **Bannières** : galons dorés haut et bas, glands, médaillon en losange.
- **Éclairage local** : 8 appliques murales (x = -15,5) avec halo et flaque de lumière au sol, plus une herse d'éclairage (x -9,2…-13,2, y 12,6) avec projecteurs et halos.
- **Accessoires dispersés** : 44 détails régionaux au sol dans les allées (feuilles, galets, confettis, etc.).
- **Signatures régionales** :
  - États-Unis : plaques de rue, boîte aux lettres, mini-drapeau rayé.
  - Mexique : 2ᵉ guirlande de papel picado, pots de talavera.
  - Russie : palissade sculptée et lanternes.
  - Canada : bandes de patinoire, feuilles d'érable au sol, bancs.

Zones de sécurité inchangées et vérifiées par le test : rien dans le volume de la table, rien au-dessus, allée droite basse, rien à x > 13,6.

## 08-tables : précision et lisibilité
- Instances de drapeau : **10 à 81** (avant 2 à 27). Budget relevé de 64 à **128**.
- Étoiles : 6 branches effilées (2 tronçons par rayon) + cœur à 16 côtés (avant : 3 barres croisées).
- Disques : polygone à 16 côtés (avant : octogone).
- Fleur de lys : pointe du pétale central, volutes et socle.
- Cadre de lisibilité sombre sur les 4 bords et losanges de coin (couleur des lignes).
- **Lisibilité de la balle** : les couleurs dont la luminance dépasse 0,7 (blancs de Californie, Texas, Nouvelle-Écosse, jaunes pâles) sont ramenées à une luminance d'environ 0,68 (gris chaud). Les autres couleurs sont atténuées de 10 % comme avant. Toutes les couches restent sous l'ombre de la balle (dessus ≤ -0,005).
- `flagPalette()` renvoie toujours les couleurs **brutes** du drapeau (compatibilité phare 06, foule, feux d'artifice).

## Performance
- Tout est construit une fois par arène dans `setup`, puis mis en cache. À l'image, on ne fait que la translation et l'alpha de transition.
- Max 547 instances pour l'arène et ≤ 81 pour la table, dans les mêmes 5 lots instanciés qu'avant. Aucun nouvel appel de dessin, aucune texture, aucun nouveau pipeline. Le coût GPU est négligeable devant le budget de 2500, donc on garde de la marge pour 60 FPS. Les halos additifs restent ≤ 20 par salle.

## Tests
`bash 02-arenes/test/run-test.sh` et `bash 08-tables/test/run-test.sh` (compilation isolée de la partie pure, dans /tmp).
Build complet : copie dans /tmp (`swift build -c release --product Pong3D`), « Build of product 'Pong3D' complete! ».

## Passe de textures CC0 (addendum alpha 1.0, 30 nov., 14 h 25)
- **Interface** : `A3Textures.material(A3Mat)` ou `A3Textures.material("wood_floor", kit)` renvoie une `MTLTexture` (albédo), mise en cache par matériau.
- **Branchement CC0** :
  - Au setup, `A3Textures.bindLibrary` branche `A3Textures.provider` sur `TextureLibrary.material(nom).albedo`, la bibliothèque `assets/textures-cc0` (Poly Haven / ambientCG).
  - `TextureLibrary.configure` est idempotent. Un nom absent (source « procédural ») renvoie nil, et A3 essaie alors le candidat suivant.
- **Repli procédural** : si aucun nom n'est trouvé, A3 utilise une texture 256², tuilable, avec mipmaps (15 matériaux générés en 0,04 s).
- L'intégrateur peut remplacer `A3Textures.provider`. Rien d'autre à brancher.
- **Alias** : les correspondances clé A3 → dossier sont dans `textures-wishlist.txt`, au format « souhait -> matériau » que lit `TextureLibrary.loadAliases`.
- **Rien n'a été téléchargé par A3**, et A3 n'a pas touché à `assets/` ni à `LICENSES.md`.
- **Rendu en « détail multiplicatif »** : des plans fins posés sur les surfaces existantes, dessinés dans `drawOpaque` avec la profondeur en lecture seule.
  - Le fragment renvoie albédo / moyenne de l'albédo (mip 1×1). La couleur moyenne et l'éclairage de la salle sont donc conservés : on ajoute seulement les fibres, joints, lattes et grain.
  - Le brouillard estompe le détail au loin. Le glissement d'arène du menu (décalage + alpha) est appliqué.

Résolution vérifiée sur cette machine (`TextureLibrary` réelle, toutes les textures en 1024², 11 mips) :

| clé A3 | texture CC0 | origine |
|---|---|---|
| wood_floor | bois-parquet | polyhaven:wood_floor |
| concrete | beton | polyhaven:concrete |
| bleachers | bois-vieux | polyhaven:old_wood_floor |
| seat_fabric, table_felt | tissu-laine | polyhaven:knitted_fleece |
| brick | brique-rouge | polyhaven:red_brick |
| stone_blocks, sandstone | pierre | polyhaven:rustic_stone_wall |
| tile | carrelage-terracotta | polyhaven:terracotta_floor_tiles |
| terrazzo | terrazzo | polyhaven:terrazzo_tiles |
| plaster | platre | polyhaven:grey_plaster |
| adobe | argile-adobe | polyhaven:clay_plaster |
| metal_plate | metal-plaque | polyhaven:metal_plate |
| cobblestone | pave | polyhaven:cobblestone_01 |
| wood_logs | bois-planches | polyhaven:brown_planks_03 |

| Surface | Force | Taille d'une tuile | Matériau |
|---|---|---|---|
| Sol (32 × 36) | 0,60 | 2 à 4 m | régional |
| Mur gauche | 0,55 | 2,4 à 4 m | régional |
| Gradins, 5 marches | 0,65 | 1,6 m | `bleachers` |
| Assises des 3 premiers rangs | 0,50 | 0,6 m | `seat_fabric` |
| Plafond | 0,45 | 2 à 3 m | `metal_plate`, ou `wood_logs` (vigas, isbas) |
| Table | **0,22** | 1,2 m | `table_felt`, à y = -0,003 : au-dessus des couches du drapeau, sous les lignes et l'ombre de la balle |

Sur la table, la moyenne est conservée. La luminance du drapeau et son plafond de lisibilité (`TablesBuild.readable`) restent donc inchangés en moyenne.
La modulation locale reste discrète. `flagPalette` est inchangée.

**Matériaux par région** (sol / mur) — adobe = argile-adobe, terrazzo pour Miami et CDMX :
- **États-Unis**
  - NY, Chicago, Boston : parquet / brique
  - Arizona : pierre (grès) / adobe
  - Venice-SF : planches / stuc
  - San Antonio : tomettes / adobe, plafond en vigas (planches)
  - Miami : terrazzo / stuc
  - Red Rocks : grès / grès
- **Mexique**
  - Chichén Itzá : pierre / pierre
  - Guadalajara, Oaxaca : tomettes terracotta / adobe
  - CDMX : terrazzo / pierre (tezontle)
  - Monterrey : béton / pierre
- **Russie**
  - Baïkal : planches / rondins
  - Place Rouge : pavés / brique
  - Saint-Pétersbourg, Kazan : pierre / stuc
  - Iekaterinbourg : béton / brique
- **Canada**
  - Vieux-Québec : pavés / pierre
  - Gastown : pavés / brique
  - Toronto-Ottawa : parquet / pierre
  - Calgary, Saskatchewan : parquet / rondins
  - Winnipeg : parquet / brique
  - Peggy's Cove : quai / granit
  - Hopewell : grès / rondins
  - St. John's : planches / stuc

**Performance** :
- Au plus 5 appels de dessin par image pour l’arène (1 par matériau, 11 plans) et 1 pour la table. Aucune nouvelle géométrie lourde.
- Textures réutilisées entre arènes et mises en cache, aussi par TextureLibrary pour les autres sections.
  - CC0 1024² : 13 textures distinctes, 5,6 Mo chacune avec ses mips, soit environ 73 Mo de mémoire GPU, préchargés une fois au setup (0,25 s mesuré pour les 15 clés), donc sans saccade en jeu.
  - Repli procédural : environ 5 Mo.
- Échantillonnage avec mipmaps trilinéaires et filtrage anisotrope ×8.
- Trois tampons tournants de 64 plans par section. Aucune allocation par image.

**Tests** :
- `bash textures/test/run-test.sh` : 15 matériaux, moyenne, contraste et raccord de tuile.
- `bash textures/test/shader-check.sh` : compile le nuanceur Metal et crée le pipeline sur le GPU, sans fenêtre.
