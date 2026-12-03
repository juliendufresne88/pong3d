# Checklist Steam — Pong 3D (accès anticipé)

Document local, **non publié**. Inventaire en lecture seule du dépôt `~/Pong3D` (instantané du 30 novembre 2026, vers 14 h 20, heure de Toronto, UTC-5), plus exigences Steamworks lues le **même jour**.

Rien dans ce fichier n’autorise à créer un compte, à payer les 100 $ US, ni à mettre une page en ligne. Ces étapes restent à Julien (voir aussi `RESTE-A-FAIRE.md`).

---

## (a) Exigences Steamworks pour l’accès anticipé

Sources officielles lues le **30 novembre 2026** (heure de Toronto, UTC-5) :

| Sujet | Page officielle |
|---|---|
| Inscription partenaire / frais Steam Direct | https://partner.steamgames.com/steamdirect/ |
| Onboarding (identité, banque, taxes, délais) | https://partner.steamgames.com/doc/gettingstarted/onboarding |
| Accès anticipé (règles, FAQ, activation) | https://partner.steamgames.com/doc/store/earlyaccess |
| Options de sortie / « Bientôt disponible » | https://partner.steamgames.com/doc/store/types |
| Page « Coming Soon » | https://partner.steamgames.com/doc/store/coming_soon |
| Processus de révision (page et build) | https://partner.steamgames.com/doc/store/review_process |
| Questionnaire sur le contenu (dont l’IA générative) | https://partner.steamgames.com/doc/gettingstarted/contentsurvey |
| Page boutique | https://partner.steamgames.com/doc/store/page |
| Visuels — aperçu | https://partner.steamgames.com/doc/store/assets |
| Visuels boutique (capsules, captures) | https://partner.steamgames.com/doc/store/assets/standard |
| Visuels de bibliothèque | https://partner.steamgames.com/doc/store/assets/libraryassets |

Les libellés exacts dans le tableau de bord Steamworks peuvent changer. En cas de doute, c’est le texte en ligne de partner.steamgames.com qui prime.

### Frais Steam Direct (100 $ US)

- **100,00 $ US** (ou équivalent) par produit à distribuer sur Steam, payables avec un moyen de paiement Steam de la région, **sauf** le Porte-monnaie Steam.
- Le frais **n’est pas remboursable**, mais il est **récupérable** dans le paiement qui suit un revenu brut ajusté d’au moins **1 000,00 $ US** (boutique Steam et achats dans l’application).
- Le paiement des revenus (et la récupération du frais) peut être retenu si le dépôt est contesté, remboursé ou jugé frauduleux.
- Source : https://partner.steamgames.com/steamdirect/ et la section « Product Submission Fee » de l’onboarding.

### Délai d’attente avant la sortie

- Période d’attente de **21 jours** entre le paiement du frais d’application et le moment où le jeu **peut sortir**. Valve s’en sert pour vérifier l’identité du partenaire.
- La révision de la page et du build, de son côté, prend en général **1 à 5 jours**. Il est demandé de soumettre la demande de révision **au moins 7 jours ouvrables** avant la date où l’on veut la page en ligne (documentation « Coming Soon »).
- Sources : https://partner.steamgames.com/doc/gettingstarted/onboarding et https://partner.steamgames.com/doc/store/coming_soon

### Informations fiscales et bancaires

À préparer **par Julien** (on ne les demande pas ici, on ne les remplit pas) :

- Identification légale de l’entité qui signe (nom légal, pas un surnom ni un « doing business as »). On peut s’inscrire comme particulier (« sole proprietorship ») : le nom doit alors être le vrai prénom et nom, identiques au compte bancaire.
- Coordonnées bancaires (institution, transit, compte, adresse de la banque) : le titulaire du compte doit correspondre au nom fourni à l’inscription.
- Questionnaire fiscal : selon le cas, informations du type **W-9** (États-Unis) ou **W-8BEN** (pays ayant une convention fiscale avec les États-Unis). Pour un particulier ou une société au Québec / au Canada, c’est typiquement un formulaire de non-résident américain (W-8BEN / W-8BEN-E).
- Une fois envoyées, les infos fiscales sont vérifiées par un tiers : **jusqu’à 30 jours**, parfois des pièces en plus. On ne peut pas les modifier tant que cette vérification n’est pas finie.
- Source : https://partner.steamgames.com/doc/gettingstarted/onboarding

Il faudra aussi signer électroniquement l’accord de confidentialité et le **Steam Distribution Agreement**.

### Révision de la page et du build

- Quand la liste « Your Store Presence » est complète, on marque le produit **prêt pour révision**. Valve lance le jeu, regarde la page, vérifie la configuration et l’absence de comportement nuisible (1 à 5 jours typiquement).
- Pour l’accès anticipé, il faut avoir coché l’onglet Early Access **et** répondu à toute la FAQ. Valve révise la page et la FAQ avant la sortie en accès anticipé.
- Le questionnaire sur le contenu doit être rempli **avant** l’envoi en révision. Les réponses sont comparées au build et à la page.
- Sources : https://partner.steamgames.com/doc/store/review_process et https://partner.steamgames.com/doc/gettingstarted/contentsurvey

### Page « bientôt disponible » : au moins deux semaines

- Après approbation, on publie la page comme **Coming Soon** : les clients voient la fiche et peuvent l’ajouter à leur liste de souhaits, **sans acheter ni jouer**.
- **Obligatoire : la page « Coming Soon » doit rester visible au moins deux semaines avant que le produit soit jouable**, y compris en accès anticipé.
- Quand la date de sortie affichée entre dans les 14 jours, on ne peut plus la changer sans contacter Valve.
- Sources : https://partner.steamgames.com/doc/store/coming_soon et https://partner.steamgames.com/doc/store/types

Conséquence concrète : même si le build est prêt demain, il faut compter **le maximum de** : 21 jours après le paiement, révision (1–5 jours, à soumettre ~7 jours ouvrables à l’avance), et **14 jours** de page publique. Ces délais se chevauchent en partie, mais on ne sort pas « le soir même ».

### Questionnaire sur le contenu, y compris l’IA générative

https://partner.steamgames.com/doc/gettingstarted/contentsurvey (lu le 30 novembre 2026) :

1. **Contenu général** — sert à produire des cotes d’âge régionales affichées sur la page.
2. **Contenu mature** — violence, sexualité, etc. Il faut déclarer tout le contenu adulte présent dans les builds, même s’il n’est pas accessible dans le jeu.
3. **Contenu d’intelligence artificielle générative** — vise le contenu **vu ou entendu par le joueur**, pas le simple gain d’efficacité d’un outil interne :
   - **Pre-Generated** : images, sons, récit, localisation, etc. produits avec l’aide d’une IA pendant le développement et livrés avec le jeu.
   - **Live-Generated** : contenu généré **pendant** l’exécution. Il faut alors décrire les garde-fous contre un contenu illégal.

Pour Pong 3D, au 30 novembre 2026 :

- Il n’y a **pas** de génération d’IA en direct dans le moteur (pas de Live-Generated apparent).
- Les **histoires** (`assets/text/stories.json`, bible encore en cours) et une partie des textes ont été rédigés avec l’aide d’agents. C’est très probablement du **Pre-Generated** à déclarer, à moins que Julien confirme une rédaction entièrement humaine.
- L’origine des **portraits** `design/characters/*.png` n’est pas documentée : si une IA d’image a servi, il faut le déclarer.
- La musique et les bruits du jeu sont **synthétisés en temps réel par du code déterministe** (`core/src/audio.c`), pas par un modèle génératif : ce n’est pas de l’IA générative au sens du questionnaire, d’après la doc (contenu « created with the help of AI tools »). En cas de doute, poser la question à Valve.
- Les textures d’arène CC0 et le globe NASA ne sont pas de l’IA. Les textures de raquettes sont procédurales (code).

### Questions de la FAQ de l’accès anticipé

https://partner.steamgames.com/doc/store/earlyaccess — questions que Valve demande de remplir (et de tenir à jour) :

1. Why Early Access? What are your goals?
2. Approximately how long will this game be in Early Access?
3. How is the full version planned to differ from the Early Access version?
4. What is the current state of the Early Access version? What can a customer buy and use today?
5. Will the game be priced differently during and after Early Access?
6. How are you planning on involving the Community in your development process?

Brouillons de réponses : `store-page/DESCRIPTION.md`.  
Règles importantes de la même page : ne pas promettre une date de fin ou des ajouts certains ; vendre l’état **actuel** ; ne pas lancer sans jeu jouable (un trailer de gameplay est un minimum) ; ne pas lancer si le jeu est déjà fini ; ne pas vendre plus cher sur Steam qu’ailleurs ; afficher la marque Early Access partout où des clés Steam sont vendues.

### Formats des visuels (août 2024 et doc actuelle, lue le 30 novembre 2026)

**Boutique** — https://partner.steamgames.com/doc/store/assets et https://partner.steamgames.com/doc/store/assets/standard :

| Élément | Obligatoire ? | Format |
|---|---|---|
| Header capsule | oui | 920 × 430 px |
| Small capsule | oui | 462 × 174 px (logo lisible même tout petit) |
| Main capsule | oui | 1232 × 706 px |
| Vertical capsule | oui | 748 × 896 px |
| Captures | oui | au moins 1920 × 1080, ratio 16:9, minimum typique de 5 (nous en préparons 8 ou plus) |
| Page background | non | 1438 × 810 px |

**Bibliothèque** — https://partner.steamgames.com/doc/store/assets/libraryassets :

| Élément | Obligatoire ? | Format |
|---|---|---|
| Library capsule | oui | 600 × 900 px |
| Library hero | oui | 3840 × 1240 px, **sans texte**, zone sûre 860 × 380 au centre |
| Library logo | oui | PNG transparent, 1280 px de large et/ou 720 px de haut, seulement le titre / logotype |
| Library header | oui | 920 × 430 px |

Les anciennes plus petites dimensions ne sont plus acceptées. Les capsules ne doivent pas contenir de citations ou de texte hors titre.

---

## (b) et (c) Inventaire des droits

Méthode : parcours en lecture seule de `~/Pong3D` (sources, `assets/`, `design/`, `LICENCES.md`, `assets/LICENCES-textures.txt`, `assets/textures-cc0/`, `assets/planete/`, `core/src/noc.c`, `core/src/arenas.c`, `design/characters/`). Aucune source du jeu de travail n’a été modifiée pour cet inventaire.

Légende des statuts : **OK** (droit d’usage commercial raisonnablement établi, avec les conditions habituelles) · **À VÉRIFIER** (il manque une preuve, une autorisation ou un avis juridique) · **À REMPLACER** (risque élevé : à retirer ou renommer avant une vente).

### Textures

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Textures de raquettes et de balle (`ProcTextures.swift`) | Générées en procédural au lancement, aucun fichier photo. Œuvre de Krackhead Productions d’après `assets/LICENCES-textures.txt`. | OK | Conserver. Garder la notice dans le build. |
| Globe terrestre `assets/planete/terre-3840.jpg` | NASA Visible Earth / Blue Marble, domaine public. Notice dans `assets/planete/LICENCE.txt`. Téléchargé le 30 nov. 2026 (vignette 3840 px, Wikimedia). | OK | Conserver la notice NASA dans le jeu et sur la page si on veut créditer. |
| Bibliothèque `assets/textures-cc0/` (63 matériaux, 58 Poly Haven, 5 ambientCG, cartes 1k) | Chaque entrée de `index.json` déclare **CC0 1.0**, avec URL et auteurs. CC0 permet l’usage commercial sans attribution (on crédite quand même). | OK, avec une réserve | **Compléter `LICENSES.md`**, dont le tableau était encore vide le 30 nov. 2026 alors que `index.json` est rempli. Joindre les notices au build. |
| Script `textures-cc0/fetch.py` | Outil de téléchargement, pas un actif joueur. | OK (hors build) | Ne pas le livrer dans le dépôt Steam (le script de démo l’exclut déjà). |

Table détaillée des 63 matériaux (tous CC0 1.0 d’après `index.json`) :

| Dossier | Titre | Source | URL | Auteur(s) | Licence | Statut |
|---|---|---|---|---|---|---|
| `bois-parquet` | Wood Floor | Poly Haven | https://polyhaven.com/a/wood_floor | Dimitrios Savva | CC0 1.0 | OK |
| `bois-parquet-use` | Wood Floor Worn | Poly Haven | https://polyhaven.com/a/wood_floor_worn | Dimitrios Savva | CC0 1.0 | OK |
| `bois-vieux` | Old Wood Floor | Poly Haven | https://polyhaven.com/a/old_wood_floor | Guillaume Monsergent | CC0 1.0 | OK |
| `bois-planches` | Brown Planks 03 | Poly Haven | https://polyhaven.com/a/brown_planks_03 | Rob Tuytel | CC0 1.0 | OK |
| `bois-peint-noir` | Black Painted Planks | Poly Haven | https://polyhaven.com/a/black_painted_planks | Dimitrios Savva | CC0 1.0 | OK |
| `bois-peint-bleu` | Blue Painted Planks | Poly Haven | https://polyhaven.com/a/blue_painted_planks | Rob Tuytel | CC0 1.0 | OK |
| `bois-raquette` | Wood Table 001 | Poly Haven | https://polyhaven.com/a/wood_table_001 | Dimitrios Savva, Rico Cilliers | CC0 1.0 | OK |
| `beton` | Concrete | Poly Haven | https://polyhaven.com/a/concrete | Rob Tuytel | CC0 1.0 | OK |
| `beton-brosse` | Brushed Concrete  | Poly Haven | https://polyhaven.com/a/brushed_concrete | Dario Barresi, Dimitrios Savva | CC0 1.0 | OK |
| `beton-ebreche` | Chipped Concrete | Poly Haven | https://polyhaven.com/a/chipped_concrete | Amal Kumar | CC0 1.0 | OK |
| `beton-bloc` | Concrete Block Wall | Poly Haven | https://polyhaven.com/a/concrete_block_wall | Charlotte Baglioni | CC0 1.0 | OK |
| `beton-peint` | Painted Concrete | Poly Haven | https://polyhaven.com/a/painted_concrete | Dario Barresi, Dimitrios Savva | CC0 1.0 | OK |
| `beton-sol-peint` | Concrete Floor Painted | Poly Haven | https://polyhaven.com/a/concrete_floor_painted | Rob Tuytel | CC0 1.0 | OK |
| `beton-dalles` | Concrete Tiles 02 | Poly Haven | https://polyhaven.com/a/concrete_tiles_02 | Charlotte Baglioni | CC0 1.0 | OK |
| `metal-plaque` | Metal Plate | Poly Haven | https://polyhaven.com/a/metal_plate | Rob Tuytel | CC0 1.0 | OK |
| `metal-plaque-2` | Metal Plate 02 | Poly Haven | https://polyhaven.com/a/metal_plate_02 | Rob Tuytel | CC0 1.0 | OK |
| `metal-bleu` | Blue Metal Plate | Poly Haven | https://polyhaven.com/a/blue_metal_plate | Rob Tuytel | CC0 1.0 | OK |
| `metal-tole` | Box Profile Metal Sheet | Poly Haven | https://polyhaven.com/a/box_profile_metal_sheet | Amal Kumar | CC0 1.0 | OK |
| `metal-rouille` | Rusty Metal | Poly Haven | https://polyhaven.com/a/rusty_metal | Rob Tuytel | CC0 1.0 | OK |
| `metal-grille` | Metal Grate Rusty | Poly Haven | https://polyhaven.com/a/metal_grate_rusty | Rob Tuytel, Dimitrios Savva | CC0 1.0 | OK |
| `metal-volet` | Painted Metal Shutter | Poly Haven | https://polyhaven.com/a/painted_metal_shutter | Dario Barresi, Rico Cilliers, Charlotte Baglioni | CC0 1.0 | OK |
| `tole-ondulee` | Corrugated Iron | Poly Haven | https://polyhaven.com/a/corrugated_iron | Jenelle van Heerden, Dimitrios Savva | CC0 1.0 | OK |
| `conteneur` | Container Side | Poly Haven | https://polyhaven.com/a/container_side | Dimitrios Savva | CC0 1.0 | OK |
| `mur-usine` | Factory Wall | Poly Haven | https://polyhaven.com/a/factory_wall | Rob Tuytel | CC0 1.0 | OK |
| `facade-carreaux` | Rectangular Facade Tiles | Poly Haven | https://polyhaven.com/a/rectangular_facade_tiles | Charlotte Baglioni | CC0 1.0 | OK |
| `facade-carreaux-2` | Rectangular Facade Tiles 02 | Poly Haven | https://polyhaven.com/a/rectangular_facade_tiles_02 | Charlotte Baglioni | CC0 1.0 | OK |
| `brique` | Brick Wall 001 | Poly Haven | https://polyhaven.com/a/brick_wall_001 | Rob Tuytel, Dimitrios Savva | CC0 1.0 | OK |
| `brique-rouge` | Red Brick | Poly Haven | https://polyhaven.com/a/red_brick | Rob Tuytel | CC0 1.0 | OK |
| `brique-peinte` | Painted Brick | Poly Haven | https://polyhaven.com/a/painted_brick | Amal Kumar | CC0 1.0 | OK |
| `platre` | Grey Plaster | Poly Haven | https://polyhaven.com/a/grey_plaster | Rob Tuytel | CC0 1.0 | OK |
| `platre-bleu` | Blue Plaster Wall | Poly Haven | https://polyhaven.com/a/blue_plaster_wall | Dimitrios Savva | CC0 1.0 | OK |
| `platre-abime` | Damaged Plaster | Poly Haven | https://polyhaven.com/a/damaged_plaster | Amal Kumar | CC0 1.0 | OK |
| `argile-adobe` | Clay Plaster | Poly Haven | https://polyhaven.com/a/clay_plaster | Amal Kumar | CC0 1.0 | OK |
| `marbre` | Marble 01 | Poly Haven | https://polyhaven.com/a/marble_01 | Rob Tuytel | CC0 1.0 | OK |
| `terrazzo` | Terrazzo Tiles | Poly Haven | https://polyhaven.com/a/terrazzo_tiles | Amal Kumar | CC0 1.0 | OK |
| `carrelage-terracotta` | Terracotta Floor Tiles | Poly Haven | https://polyhaven.com/a/terracotta_floor_tiles | Dimitrios Savva | CC0 1.0 | OK |
| `carrelage-damier` | Checkered Pavement Tiles | Poly Haven | https://polyhaven.com/a/checkered_pavement_tiles | Amal Kumar | CC0 1.0 | OK |
| `toit-tuiles` | Clay Roof Tiles | Poly Haven | https://polyhaven.com/a/clay_roof_tiles | Amal Kumar | CC0 1.0 | OK |
| `asphalte` | Asphalt 02 | Poly Haven | https://polyhaven.com/a/asphalt_02 | Rob Tuytel | CC0 1.0 | OK |
| `pave` | Cobblestone 01 | Poly Haven | https://polyhaven.com/a/cobblestone_01 | Rob Tuytel | CC0 1.0 | OK |
| `sable` | Coast Sand 01 | Poly Haven | https://polyhaven.com/a/coast_sand_01 | Rob Tuytel | CC0 1.0 | OK |
| `sable-humide` | Damp Beach Sand | Poly Haven | https://polyhaven.com/a/damp_beach_sand | Dimitrios Savva | CC0 1.0 | OK |
| `herbe` | Leafy Grass | Poly Haven | https://polyhaven.com/a/leafy_grass | Charlotte Baglioni | CC0 1.0 | OK |
| `gravier` | Gravel | Poly Haven | https://polyhaven.com/a/gravel | Dimitrios Savva | CC0 1.0 | OK |
| `neige` | Snow 02 | Poly Haven | https://polyhaven.com/a/snow_02 | Rob Tuytel | CC0 1.0 | OK |
| `pierre` | Rustic Stone Wall | Poly Haven | https://polyhaven.com/a/rustic_stone_wall | Dimitrios Savva | CC0 1.0 | OK |
| `bambou` | Bamboo Wall | Poly Haven | https://polyhaven.com/a/bamboo_wall | Amal Kumar | CC0 1.0 | OK |
| `moquette` | Dirty Carpet | Poly Haven | https://polyhaven.com/a/dirty_carpet | Rohit Seervi | CC0 1.0 | OK |
| `caoutchouc-dalles` | Rubber Tiles | Poly Haven | https://polyhaven.com/a/rubber_tiles | Amal Kumar | CC0 1.0 | OK |
| `piste-caoutchouc` | Rubberized Track | Poly Haven | https://polyhaven.com/a/rubberized_track | Charlotte Baglioni | CC0 1.0 | OK |
| `tissu-denim` | Denim Fabric | Poly Haven | https://polyhaven.com/a/denim_fabric | Rob Tuytel | CC0 1.0 | OK |
| `tissu-jersey` | Cotton Jersey | Poly Haven | https://polyhaven.com/a/cotton_jersey | colormass, Rico Cilliers | CC0 1.0 | OK |
| `tissu-molleton` | Jogging Melange | Poly Haven | https://polyhaven.com/a/jogging_melange | colormass, Rico Cilliers | CC0 1.0 | OK |
| `tissu-laine` | Knitted Fleece | Poly Haven | https://polyhaven.com/a/knitted_fleece | colormass, Rico Cilliers | CC0 1.0 | OK |
| `tissu-lin` | Rough Linen | Poly Haven | https://polyhaven.com/a/rough_linen | colormass, Rico Cilliers | CC0 1.0 | OK |
| `cuir-brun` | Brown Leather | Poly Haven | https://polyhaven.com/a/brown_leather | Rob Tuytel | CC0 1.0 | OK |
| `cuir-rouge` | Leather Red 02 | Poly Haven | https://polyhaven.com/a/leather_red_02 | Rob Tuytel | CC0 1.0 | OK |
| `cuir-blanc` | Leather White | Poly Haven | https://polyhaven.com/a/leather_white | Rob Tuytel | CC0 1.0 | OK |
| `liege` | Cork001 | ambientCG | https://ambientcg.com/view?id=Cork001 | ambientCG (Lennart Demes) | CC0 1.0 | OK |
| `plastique` | Plastic010 | ambientCG | https://ambientcg.com/view?id=Plastic010 | ambientCG (Lennart Demes) | CC0 1.0 | OK |
| `filet` | Net002A | ambientCG | https://ambientcg.com/view?id=Net002A | ambientCG (Lennart Demes) | CC0 1.0 | OK |
| `tissu-carbone` | Fabric004 | ambientCG | https://ambientcg.com/view?id=Fabric004 | ambientCG (Lennart Demes) | CC0 1.0 | OK |
| `facade-verre` | Facade001 | ambientCG | https://ambientcg.com/view?id=Facade001 | ambientCG (Lennart Demes) | CC0 1.0 | OK |

### Musique

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Thèmes et effets en jeu | Aucun fichier audio dans le dépôt. Tout est synthétisé en temps réel par `core/src/audio.c` (oscillateurs, bruit filtré, thèmes des mondes écrits pour le jeu, mélodies par hachage déterministe). `LICENCES.md` : musique originale de l’équipe, aucune œuvre existante, aucun échantillon. | OK | Conserver. Mentionner « musique originale synthétisée » dans les crédits. Le trailer peut reprendre ce son de jeu. |
| Musique tierce / ElevenLabs Music | Aucun fichier trouvé au 30 nov. 2026. | OK (absent) | Si on en ajoute plus tard : un **forfait payant** est exigé pour l’usage commercial ; les conditions Music (lues le 30 nov. 2026, https://elevenlabs.io/music-terms) limitent l’usage « indie » (seuils de revenu). Vérifier le plan **avant** d’embarquer le moindre fichier. |

### Voix

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Voix dans le build actuel | Aucun fichier voix, aucun crédit ElevenLabs dans les ressources du jeu. | OK (absent) | Rien à faire pour l’alpha actuelle. |
| ElevenLabs (si des voix sont ajoutées) | Le forfait **gratuit** n’inclut **pas** de licence commerciale (https://elevenlabs.io/docs/help-center/legal/can-i-publish-the-content-i-generate-on-the-platform, lu le 30 nov. 2026). Les forfaits **payants** incluent une licence commerciale, sous réserve des conditions du service, hors services Bêta, et tant que le plan reste valide au moment de la génération. Les clés API ne doivent jamais apparaître dans le jeu, la page ou un dépôt public. | À VÉRIFIER (si usage futur) | Avant toute voix vendue avec le jeu : confirmer que le clip a été généré sous un **plan payant** de Julien, archiver la preuve (facture / date), et relire les conditions alors en vigueur. Sinon : **À REMPLACER** par une voix originale ou une banque clairement commerciale. |

### Sons

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Effets (rebonds, menus, foule, etc.) | Synthèse interne, pas de banque tierce trouvée. | OK | Conserver. |

### Polices

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Audiowide (`assets/fonts/Audiowide-Regular.ttf`) | SIL Open Font License 1.1, © 2012 Brian J. Bonislawsky / Astigmatic. Nom réservé « Audiowide ». Source google/fonts. | OK | Livrer la police **et** `OFL-Audiowide.txt`. Ne pas vendre la police seule, ne pas publier une version modifiée sous le nom Audiowide. |
| Exo 2 (`assets/fonts/Exo2.ttf`) | SIL Open Font License 1.1, The Exo 2 Project Authors. | OK | Livrer `OFL-Exo2.txt` avec le build (déjà prévu par `build-wip.sh` / le script de démo). |

### Drapeaux, noms et emblèmes de pays

Les drapeaux du jeu sont **dessinés en procédural** (bandes, formes simplifiées : `SectionTables.swift`, `PongFlagPalette`, `RegionScenery.swift`), pas des fichiers officiels scannés. Ça n’enlève pas les règles sur les **symboles officiels**.

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Drapeaux nationaux et d’États (US, MX, RU, provinces CA, etc.) | Reproduction stylisée dans la table, la foule, les feux, le phare. Dans plusieurs pays, le drapeau n’est pas protégé par le droit d’auteur, mais l’usage commercial, l’impression d’un patronage de l’État, ou certains emblèmes (armoiries, sceaux) sont réglementés. | À VÉRIFIER | Faire relire par un avocat (droit des marques / protocolaire). En attendant : rester sur des palettes **stylisées**, éviter les armoiries officielles, et ne pas laisser croire à un endorsement gouvernemental. En cas de refus : remplacer le drapeau « officiel » par des couleurs de salle sans motif protégé. |
| Fleurdelisé du Québec | Palette et motif (fond bleu, croix blanche, fleurs de lys) dans la table, le menu Échap, le décor. Le drapeau et les emblèmes du Québec sont encadrés par le droit québécois (notamment la Loi sur le drapeau et les emblèmes du Québec) ; un usage commercial fidèle peut exiger une autorisation. | À VÉRIFIER (prioritaire) | Demander si une autorisation est requise auprès des autorités compétentes du Québec, **avant** la page publique. Alternative : une table « bleu et blanc » clairement **inspirée**, sans reproduire le fleurdelisé officiel. Ne pas laisser entendre que le gouvernement du Québec endosse le jeu. |
| Drapeau acadien, Bluenose, autres symboles régionaux | Présents dans le décor de la Nouvelle-Écosse / du Nouveau-Brunswick (`SectionArenes.swift`). La goélette Bluenose est un symbole souvent protégé. | À VÉRIFIER | Vérifier les marques (Bluenose, etc.). Au besoin, styliser davantage ou retirer le nom / la silhouette trop fidèle. |
| Château Frontenac / Fairmont, Ivy League, autres noms | Lore et accessoires d’arènes (Québec, Massachusetts « Ivy League », etc.). « Ivy League » est une marque. Le Château Frontenac est un établissement et une marque. | À VÉRIFIER / à renommer au besoin | Remplacer « Ivy League » par une formule neutre (« vieux collège de la côte Est »). Vérifier les noms d’établissements. |
| Codes et noms de pays (CAN, US, QUE, TPE « Taipei chinois », etc.) | Affichés comme identités d’arènes / de pongistes. « QUE » n’est pas un code de comité officiel. « TPE / Taipei chinois » est une dénomination typiquement olympique. | À VÉRIFIER | Préférer des noms géographiques courants. Éviter le vocabulaire et les codes propres au CIO (voir ci-dessous). |

### Risque élevé : Olympisme (CIO)

Le CIO protège de façon agressive les mots **Olympic / Olympique / Olympiad / Jeux olympiques**, les **anneaux**, les emblèmes, et souvent la présentation des **comités nationaux olympiques** (CNO) et de leurs tenues.

Constat dans le dépôt (30 nov. 2026) :

- `core/src/noc.c` : base des « CNO ayant aligné au moins un pongiste aux Jeux olympiques, 1988 à 2024 », couleurs de « drapeau ou maillot olympique », ajout « hors CIO : Québec (QUE) ».
- `core/include/pong3d.h` : commentaire « CNO du tennis de table olympique ».
- `QuitMenu.swift` : tirage du pays du pongiste « parmi les CNO olympiques » ; « kit olympique aux couleurs du pays tiré ».
- `core/src/arenas.c`, arène de **Moscou** (index 14, visible par le joueur) : style **« palais olympique »**, lore « Un palais olympique moscovite… ».

Aucun dessin des **cinq anneaux** n’a été repéré, ce qui est bien, mais le **vocabulaire** et le **principe du tirage « pays olympiques » / tenue « olympique »** suffisent à créer un risque élevé.

| Élément | Statut | Action proposée (noms neutres) |
|---|---|---|
| Mot « olympique / olympique moscovite » dans le style et le lore de l’arène Moscou | **À REMPLACER** | « palais des sports de Moscou », « grand palais de marbre », « palais aux gradins rouges ». Relire tous les textes joueur (`pg_arena_style`, `pg_arena_lore`, briefings, histoires). |
| Tirage « CNO olympiques » / « pays olympiques » du menu Échap | **À REMPLACER** | « tirage des pays », « pays de la ligue », « nations participantes ». Renommer le module en interne (liste de pays), sans référence au CIO. |
| « Kit olympique », « maillot olympique » | **À REMPLACER** | « tenue aux couleurs du pays », « maillot de ligue ». |
| Anneaux, motto, flammes, pictogrammes, « Jeux olympiques » | À surveiller (absents aujourd’hui) | Ne jamais les ajouter. Interdire ces mots dans la page Steam, le trailer et les capsules. |
| Liste inspirée des nations ayant participé au tennis de table olympique | **À VÉRIFIER** | Une liste de pays du monde, sans lien avec les Jeux et sans codes propres au CIO (ex. TPE), est beaucoup plus sûre. |

Ces remplacements sont **documentés seulement** ici : ils n’ont pas été faits dans le jeu de travail (intégrateur en cours, consigne de ne pas modifier les sources hors `steam-prep`).

### Format « séries de la LNH »

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Commentaires source (`pong3d.h`, `tournament.c`, `Tournament.swift`) | « Tournoi inter-pays (séries façon LNH) ». | À nettoyer avant un dépôt public | Remplacer les commentaires par « séries éliminatoires » / « Tournoi des nations ». Pas de changement fait dans le dépôt de travail. |
| Textes **joueur** du tournoi | « Tournoi des nations », « Séries : premier à N victoires (meilleur de 2N−1) », « Champion du Tournoi des nations », « LA COUPE ! ». Les sigles **LNH / NHL** n’apparaissent pas dans l’interface trouvée. | OK (interface), vigilance page boutique | **Ne jamais nommer la LNH ni la NHL** dans le jeu, la page Steam, les capsules, le trailer ou les brouillons publics. Dire : tournoi inter-nations, séries éliminatoires, premier à N, tableau des séries. |

### Ressemblances avec des personnes réelles

Trente personnages dans `design/characters/characters.json` (portraits PNG au même dossier) : Wyatt Calloway, Jolene Brightwater, Tanner Quill, Sierra Maddox, Prescott Delaney, Lorraine Fitzgerald-Pike, Winston Abernathy, Dominic Kowalczyk, Itzel Montoya, Rodrigo Valdivia, Ximena Carrillo, Emiliano Barragán, Citlali Ibarra, Yelena Voronova, Dmitri Kovalev, Tatyana Belova, Anatoly Sokolov, Mirra Zhdanova, Hartley Pemberton, Aisling Bannerman, Lachlan Whitcombe, Priya Sandhu-Whitlock, Étienne Lavoie, Mélodie Bouchard, Gaëlle Desrosiers, Thibault Fortin, Brynn Kowalchuk, Callum Ashdown, Tamsin Redfern, Marguerite Strand.

Noms d’apparence fictive, origines régionales (Western/Eastern US, Mexican, Russian, Canadian, Québécois, Western Canadian). Aucune mention d’un athlète réel n’a été trouvée dans le JSON. Cela n’exclut pas une ressemblance de nom, de visage ou de « coup signature ».

| Élément | Statut | Action proposée |
|---|---|---|
| Noms et biographies des 30 pongistes | À VÉRIFIER | Recherche d’homonymes notables (surtout tennis de table et vedettes locales). En cas de trop près : renommer. Ajouter une mention « personnages fictifs » sur la page. |
| Portraits PNG | À VÉRIFIER | Documenter l’auteur et la licence. Si IA : déclarer Pre-Generated au questionnaire Steam, et vérifier que la licence de l’outil permet la vente. Si photo ou likeness d’une personne réelle : **À REMPLACER**. |

### Autres

| Élément | Constat | Statut | Action proposée |
|---|---|---|---|
| Nom d’entreprise « Krackhead Productions » | Affiché à l’intro. Peut poser problème de lignes directrices Steam (ton offensant) et d’image. | À VÉRIFIER | Julien décide du nom légal (qui doit matcher banque et taxes) et du nom affiché. Un nom de boutique plus sage peut coexister avec le nom interne, si le contrat le permet. |
| Client Windows | Ébauche seulement. | — | Ne pas le vendre comme disponible. |
| Réseau | Hébergement / LAN / code, « pas de serveur public de matchmaking ». | — | Ne pas étiqueter le jeu comme online public. |
| Démo v1 de 17 h 12 et sources de travail | Hors périmètre Steam ; non copiées dans le build de démo. | — | Ne pas les publier. |
