# Contrat d'intégration — Pong 3D, améliorations du 30 nov. 2026

Intégrateur : l'exécutant des sections 1 (menu Échap) et 7 (bordure 3D du menu).
Ce fichier dit **comment livrer une section** pour qu'elle se branche au rendu sans
toucher aux sources principales. Lisez-le en entier avant de coder.

## 0. Règles (non négociables)

- **Ne modifiez rien** dans `~/Pong3D/macos/Sources/`, `~/Pong3D/core/` (et surtout pas `core/backup`),
  ni `macos/Pong 3D.app` (démo v1 17 h 12). Seul l'intégrateur copie vos fichiers dans les sources.
- **Jamais** `macos/build.sh`. Pour tester : copiez l'arbre ailleurs (`cp -R ~/Pong3D /tmp/pong-<vous>`)
  et compilez la copie avec `swift build -c release --product Pong3D`, ou laissez l'intégrateur compiler.
- Aucune suppression de fichier, aucun commit/push, aucune touche globale (System Events/osascript).
- Textures : procédurales (code) ou CC0 seulement ; licence notée dans votre README
  (l'intégrateur la reporte dans `assets/LICENCES-textures.txt`).
- Captures et gros fichiers : sur le Mac seulement (`~/Pong3D/captures/ameliorations-20261130/`).

## 1. Ce qu'on livre

Dans `~/Pong3D/contrib/sections-20261130/<NN-nom>/` :

| Fichier | Contenu |
|---|---|
| `Section<Nom>.swift` | **un** type `final class` conforme au protocole `PongSection` (ci-dessous). Noms de types/fonctions préfixés par la section (`Foule…`, `Ville…`) pour éviter les collisions. |
| `*.metal` interdit | les nuanceurs Metal sont des **chaînes Swift** compilées à l'exécution avec `device.makeLibrary(source:)` (comme `Renderer.swift`/`Rackets.swift`). SwiftPM ne compile pas les `.metal` ici. |
| `README.md` | ce que fait la section, budget mesuré, ce qu'elle **remplace** (`replaces`), limites, licences. |
| `patch.diff` (facultatif) | seulement si vous avez absolument besoin d'un changement ailleurs (ex. nouvelle donnée C). Gardez-le minuscule. |
| `ready.txt` | créé **en dernier**, une ligne : `prêt HH:MM`. L'intégrateur ne prend une section que si `ready.txt` existe. |

Le fichier `PongSections.swift` (déjà dans les sources, copie de référence ici :
`contrib/sections-20261130/PongSections.swift`) définit le protocole, le contexte et le registre.

## 2. Le protocole

```swift
protocol PongSection: AnyObject {
    var id: String { get }                       // "02-arenes", "03-foule", ...
    /// Éléments intégrés que la section remplace (le rendu d'origine est alors coupé) :
    /// "stars" (appendStars), "wirecity" (appendWireCity), "crowd" (foule de appendArenaRoom),
    /// "scenery" (regionScenery), "skybg" (fond plein écran bgPS).
    var replaces: Set<String> { get }
    /// Appelé une fois. Créez vos pipelines/buffers ici. Retournez false si échec (section ignorée).
    func setup(_ k: SectionKit) -> Bool
    /// Chaque image, avant le dessin : ajoutez des instances aux lots partagés.
    func append(_ b: inout SectionBatches, _ c: SectionContext)
    /// Chaque image : recolorer les boîtes de la table (section 8). Indices dans b.sceneBoxes :
    /// 0 plancher/table, 1 ligne centrale, 2-3 bandes, 4-5 buts, 6-9 rails, 10-11 lignes de but,
    /// 12-13 lignes de quart, 14-15 cadres des buts.
    func recolorTable(_ boxes: inout [GPUInstance], _ c: SectionContext)
    /// Passes Metal facultatives (même encodeur, couleur .bgra8Unorm, profondeur .depth32Float,
    /// sampleCount 1, cullMode .none). Restaurez rien : l'intégrateur repose son état après vous.
    func drawSky(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)        // après le fond, profondeur OFF
    func drawOpaque(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)     // après les opaques, profondeur ON (écriture)
    func drawAdditive(_ enc: MTLRenderCommandEncoder, _ c: SectionContext)   // après les lueurs, profondeur lecture seule, additif conseillé
    /// Interface 2D (pixels du drawable, origine en haut à gauche).
    func drawUI(_ ui: inout [UIVert], _ c: SectionContext)
}
```
Toutes les méthodes sauf `id` ont une implémentation vide par défaut (extension du protocole) :
implémentez seulement celles dont vous avez besoin.

### SectionKit (donné à setup)
`device: MTLDevice`, `queue: MTLCommandQueue`, `cube`/`cubeCount`, `sphere`/`sphereCount`
(maillages partagés, sommets `PgVert` = float3 pos + float3 normale, stride 24), `uniforms: MTLBuffer`
(struct `GPUUniforms`, voir `Renderer.swift` l. 252 ; côté Metal `struct Uniforms`, buffer 1),
`colorFormat` (.bgra8Unorm), `depthFormat` (.depth32Float).

### SectionContext (lecture seule, chaque image)
| Champ | Sens |
|---|---|
| `game`, `bv` | pointeur `PgGame` et `PgView` du cœur C (phase, balle, raquettes, `court_wid/ht/len`, `time_sec`) |
| `phase` | `PG_PHASE_TITLE` 0, `PLAY` 2, `PAUSE` 3, `OVER` 4, `SELECT` 5, `ARENA` 6, `BRIEFING` 7, `TRANSIT` 8 |
| `arena` | **identifiant d'arène 0…26** (`-1` si aucune) — même index que `pg_arena_*()` |
| `arenaName`, `region`, `country`, `flag`, `style`, `condition` | chaînes du cœur : ex. `"New York"`, `"New York"`, `"États-Unis"`, `"US"`, `"club sur un toit de Manhattan"` ; `flag` = code ISO pays (US, MX, CA, …) |
| `kit`, `seed` | kit procédural (`pg_arena_kit`) et graine (`pg_arena_seed`) de l'arène |
| `arenaOffsetX`, `arenaAlpha` | décalage/opacité pendant le glissement entre arènes dans le menu ; **appliquez-les** à vos instances liées à la salle (ou appelez `c.place(&arr, from:)`) |
| `world` | thème de couleurs `PG_WORLD_*` (0 néon, 1 espace, 2 plage, 3 rétro, 4 disco) |
| `time`, `dt`, `beat` | secondes, delta image, pulsation musique 0…1 |
| `eye`, `target`, `viewProj` | caméra |
| `screen` | largeur/hauteur du drawable en pixels ; `uiScale` = H/900 |
| `accent`, `accent2` | couleurs du thème |

Pour les arènes « auto » (curseur 0), `arena` = salle résolue de l'adversaire.
Liste complète : `core/src/arenas.c`. `arena` (0-based) → 0 New York, 1 Arizona, 2 Californie, 3 Texas, 4 Floride, 5 Illinois (Chicago), 6 Massachusetts, 7 Colorado (US) ; 8 Yucatán, 9 Jalisco, 10 Ville de Mexico, 11 Nuevo León, 12 Oaxaca (MX) ; 13 Sibérie, 14 Moscou, 15 Saint-Pétersbourg, 16 Tatarstan, 17 Oural (RU) ; 18 Québec, 19 Colombie-Britannique, 20 Ontario, 21 Alberta, 22 Manitoba, 23 Nouvelle-Écosse, 24 Nouveau-Brunswick, 25 Saskatchewan, 26 Terre-Neuve-et-Labrador (CA). Dans `debug-cmd.txt`, `arena N` prend N = arena+1.
Pour un **sous-drapeau** (province/état/ville), utilisez `region` (ex. `"Texas"`, `"Québec"`), sinon `flag`.

### SectionBatches (lots partagés, dessinés par le rendu commun)
`opaqueCubes`, `litSpheres` (opaques éclairés), `transCubes`, `transSpheres` (translucides, alpha < 1),
`glow` (sphères additives, lueur). La table n'est **pas** dans les lots : elle passe par `recolorTable(&boxes, c)` (indices ci-dessus). Type `GPUInstance`
(`model: float4x4`, `color: SIMD4` rgba, `extra.x` = lueur). Aides : `c.trs(x,y,z,sx,sy,sz, ry:)`,
`c.inst(m, rgb, a, glow:)`.

## 3. Ordre des passes (une image)

1. Fond plein écran `bgPS` (sauf si une section remplace `"skybg"`)
2. `drawSky` de chaque section (ordre du registre : 04-etoiles, 05-ville, 06-phare, …)
3. Opaques communs : cubes, sphères (dont `sceneBoxes` recolorées), raquettes + balle texturées
4. `drawOpaque` des sections
5. Translucides communs (profondeur lecture)
6. Lueurs communes `glow` (additif)
7. `drawAdditive` des sections (faisceau du phare, bloom de halo, …)
8. Interface 2D : HUD/menus, puis `drawUI` des sections, puis menu Échap (section 1) par-dessus tout.

Ordre du registre : 02-arenes, 08-tables, 03-foule, 04-etoiles, 05-ville, 06-phare.

## 4. Budget (Mac, 60 FPS visé, mesuré dans `captures/fps.txt`)

Le tampon d'instances commun passe à **16 384** instances par image. Budgets :

| Section | Instances max/image | Passe propre |
|---|---|---|
| 02 arènes (décor par lieu) | 2 500 | non requise |
| 03 foule | 2 500 (ou 1 draw instancié propre) | facultative |
| 04 étoiles | 300 instances **ou** 1 passe plein écran/points (préféré : nuanceur procédural) | `drawSky` |
| 05 ville futuriste | 2 500 | facultative |
| 06 phare | 50 + 1 passe additive (cône volumétrique) | `drawAdditive` |
| 08 tables | 0 (recolore `sceneBoxes`) + 64 bandes de drapeau | non |
| Total GPU | ≤ 10 ms/image sur ce Mac | |

Pas d'allocation de `MTLBuffer` par image (allouez dans `setup`), pas de `print` par image,
pas de lecture de fichier par image.

## 5. Intégration (ce que fait l'intégrateur)

1. Copie `Section<Nom>.swift` dans `macos/Sources/Pong3D/`.
2. Ajoute `Section<Nom>()` dans `PongSectionRegistry.make()`.
3. `build-wip.sh`, `make -C core test`, captures via `captures/debug-cmd.txt`
   (`play`, `arena N` 1…27, `phase N`, `model N`, `point`, `over`), FPS.
4. Si ça ne compile pas, l'intégrateur corrige lui-même et le note dans le rapport.

## 6. Précisions (mise à jour 13 h 40, intégrateur)

- L'arbre principal contient maintenant `PongSections.swift` + `makeSectionContext` (dans `QuitMenu.swift`) :
  une copie fraîche de `~/Pong3D` compile avec un registre vide. Testez votre section dans **votre copie**.
- Types exacts : `c.phase` est `Int32` (comparez à `PG_PHASE_PLAY`, pas à un `Int`) ; `c.arena`, `c.kit`, `c.world` sont `Int` ;
  `c.seed` est `UInt32` ; `c.bv.score_l/score_r` sont `Int32`.
- `GPUInstance.color.w < 0.999` dans `opaqueCubes` = rendu quand même opaque : mettez les translucides dans `transCubes`/`transSpheres`.
- Pendant le dialogue Échap (section 1) le jeu est figé mais vos `append`/`draw*` continuent d'être appelés.
- Le menu utilise désormais des cadres biseautés (section 7) : `frame(...)` du rendu les dessine tout seul.
