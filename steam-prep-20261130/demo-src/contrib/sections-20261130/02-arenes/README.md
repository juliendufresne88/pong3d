# Section 02 — Arènes peuplées et démarquées par lieu

Auteure : La Tannante · 30 nov. 2026 · fichier : `SectionArenes.swift` (classe `SectionArenes`, id `02-arenes`).

## Ce que ça fait
Chaque salle (0…26, même index que `pg_arena_*`) reçoit un **intérieur** propre au lieu réel :
- **maquettes de monuments** dans les deux coins du fond (ex. Statue de la Liberté + Empire State, Château Frontenac + cabane à sucre) ;
- **objets locaux** dans les coins proches et l'allée gauche (taxi jaune, trajinera, matriochkas, casiers à homard, piste de curling…) ;
- **végétation locale** (saguaros, agaves bleus, érables rouges, bouleaux, jacarandas, sapins de Douglas, trilles, lupins…) ;
- **couleurs du lieu** : bordure de carreaux autour de la table, 4 bannières à 3 bandes sur le mur gauche, une corde de fanions au-dessus des gradins.

`replaces` = ∅ : le décor de fond (`regionScenery`) et la foule restent ; cette section complète l'intérieur.

## Liste des 27 salles
| # | Lieu | Objets principaux |
|---|---|---|
| 0 | Manhattan, New York | Statue de la Liberté, Empire State, taxi jaune, château d'eau, borne-fontaine, platanes |
| 1 | Grand Canyon / Sonora, Arizona | mesa stratifiée, saguaros, crâne de bovin, banc d'adobe, poteries turquoise, agaves |
| 2 | Venice Beach / San Francisco, Californie | Golden Gate, poste de sauveteur, planches de surf, palmiers, séquoia, pavots dorés |
| 3 | San Antonio, Texas | façade de l'Alamo, derrick, balles de foin, crâne de longhorn, étoile solitaire néon, lupins bleus |
| 4 | Miami Beach / Cap Canaveral, Floride | fusée, poste de sauveteur art déco, flamants roses, caisses d'oranges, palmiers, hibiscus |
| 5 | Chicago, Illinois | Willis Tower, Cloud Gate, wagon du « L » sur viaduc, réverbères, jardinières |
| 6 | Boston / Cambridge, Massachusetts | tour d'horloge de briques, phare de Boston, aviron de course, casiers à homard, érables d'automne |
| 7 | Rocheuses / Red Rocks, Colorado | pic enneigé, rochers rouges, télésiège, râtelier de skis, trembles dorés, sapins enneigés |
| 8 | Chichén Itzá, Yucatán | El Castillo, cénote, ceiba, hamacs colorés, agaves, palmier |
| 9 | Guadalajara / Tequila, Jalisco | flèches de la cathédrale, tonneaux de tequila, agaves bleus, guitarrón, jacaranda |
| 10 | Ville de Mexico | Ange de l'Indépendance, Bellas Artes, trajinera de Xochimilco, jacarandas, cempasúchil |
| 11 | Monterrey, Nuevo León | Cerro de la Silla, Faro del Comercio + laser vert, poutres de la Fundidora, gril, palo verde |
| 12 | Oaxaca | Monte Albán, arbre de Tule, alebrijes, barro negro, agaves à mezcal |
| 13 | Baïkal / Transsibérien, Sibérie | isba sculptée, wagon du Transsibérien, glace du Baïkal, samovar, bouleaux, congères |
| 14 | Place Rouge, Moscou | Saint-Basile (bulbes), tour Spasskaïa + étoile rouge, matriochkas, sapins bleus |
| 15 | Néva, Saint-Pétersbourg | flèche Pierre-et-Paul, façade de l'Ermitage, pont levant, lustres, tilleuls |
| 16 | Kremlin de Kazan, Tatarstan | mosquée Qolşärif, tour Söyembikä, remparts blancs, tulipes |
| 17 | Iekaterinbourg / Oural | crête de l'Oural, cheminée d'usine, wagonnet de minerai, malachite et gemmes, pins |
| 18 | Vieux-Québec | Château Frontenac, cabane à sucre fumante, chaudières à sève, filet et bâtons de hockey, érables rouges, iris |
| 19 | Vancouver / Gastown, C.-B. | horloge à vapeur, montagnes côtières, kayak, saumons, cèdre rouge, sapins de Douglas, cornouillers |
| 20 | Toronto / Ottawa, Ontario | Tour CN, tour de la Paix, canot, chaises Muskoka, érables, trilles blancs |
| 21 | Calgary / Rocheuses, Alberta | tour de Calgary, Rocheuses, chevalet de pompage, balles de foin, chapeau du Stampede, roses sauvages |
| 22 | Winnipeg / Churchill, Manitoba | Palais législatif + Golden Boy, bison, ours polaire, silo, crocus des prairies |
| 23 | Peggy's Cove / Lunenburg, N.-É. | phare de Peggy's Cove, goélette Bluenose, casiers à homard, bouées, fleurs de mai |
| 24 | Hopewell / Hartland, N.-B. | rochers-pots, pont couvert rouge, drapeau acadien, homard, crosses de fougère, violettes |
| 25 | Prairies, Saskatchewan | silos-élévateurs rouges, piste de curling, blé et canola, lis de Philadelphie |
| 26 | St. John's, T.-N.-L. | tour Cabot, iceberg, maisons « jellybean », macareux, doris, sarracénies |

## Placement (caméras protégées)
Zones utilisées seulement : coins du fond (|x| ≥ 8, z ≈ -11,3, hauteur ≤ 6), coins proches (|x| ≥ 8, z ≈ 11,8, ≤ 2,5),
allée gauche (x ≈ -10…-12, ≤ 2,4), allée droite (x ≈ 9,6–10,2, z ≈ ±5, ≤ 1,2), mur gauche (bannières y 6,6–11,7), fanions x = -10,5, y ≈ 11.
Rien au-dessus de la table, rien dans le portail (x > 13,6). Vérifié par le test.

## Budget mesuré
181 à 257 instances par salle (budget 2 500). Construites **une fois** dans `setup` (cache), copiées chaque image ;
aucune allocation Metal, aucune lecture de fichier. Seule animation : les halos respirent (≤ 4 par salle).
Glissement du menu : `c.place` appliqué ; pendant le fondu, les opaques passent dans les lots translucides.

## Test isolé
`bash test/run-test.sh` : compile la partie pure (entre `ARENES-PURE-BEGIN/END`) avec `swiftc` dans /tmp et vérifie
budget, valeurs finies et zones interdites → **RÉUSSI** (27/27). Build complet vérifié aussi dans une copie
`/tmp/pong-latannante` (`swift build -c release --product Pong3D` : compile et lie sans erreur).

## Intégration
1. Copier `SectionArenes.swift` dans `macos/Sources/Pong3D/`.
2. Registre : voir `patch.diff` (une ligne : `s.append(SectionArenes()); s.append(SectionTables())`).

## Limites
- Formes stylisées en boîtes/sphères (pas de maillages détaillés).
- Le décor de fond existant (RegionScenery) peut faire doublon visuel pour quelques lieux (ex. phare N.-É.) ; les maquettes intérieures sont plus petites et différentes.
- Pas de capture faite (je n'ai pas lancé l'app) : à valider par l'intégrateur avec `arena N`.

## Licences
100 % procédural (code). Aucun actif externe, aucune texture. Monuments et symboles reproduits de façon stylisée.
