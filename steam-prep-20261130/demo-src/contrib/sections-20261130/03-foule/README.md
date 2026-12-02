# Section 03 — Foule détaillée

Livraison Mousse de nombril, 30 nov. 2026. Tout est procédural (aucune texture, aucun fichier média). Licence : code original pour Pong 3D, contenu généré à l'exécution, rien à reporter dans `assets/LICENCES-textures.txt`.

## Ce que ça fait

Remplace la foule actuelle de `appendArenaRoom` (une boîte 0,25×0,60×0,25 par spectateur, deux couleurs, un petit drapeau, un simple balancement) par une foule plus dense et lisible, assise sur **les mêmes bancs** (hall L=32, D=36, 5 rangées, mêmes X/Y que le rendu intégré).

- **Silhouettes variées** (8 types, tirés de la graine d'arène) : debout, grand, trapu, assis, enfant, somnolent (la tête penche, comme dans le briefing), sauteur, un bras levé.
- **Vêtements colorés** : chandails (couleurs franches, accent du thème, ou teinte du drapeau / de la région), pantalons plus sombres, tons de peau variés, parfois chapeau, écharpe, drapeau, pancarte unie (pas de texte ni de logo).
- **Animation** continue et déterministe : respiration, ola le long de l'axe Z, sauts calés sur le `beat`, drapeaux qui ondulent. Les types gardent une attitude propre.
- **Réactions aux points** : si `score_l` ou `score_r` augmente, ou au passage en `PG_PHASE_OVER`, la foule saute, lève les bras, agite les drapeaux plus vite, et quelques lueurs montent au-dessus des gradins (~1,4 s). Un léger biais selon le côté qui marque (Z < 0 / Z > 0). Aucun champ nouveau dans le contexte : les scores sont lus dans `c.bv`.

LOD : rangées 0–1 détaillées (jambes, torse, bras, tête sphère, accessoires), rangée 2 un peu allégée, rangées 3–4 surtout torse + tête (et éventuellement un chapeau). Budget mesuré à la construction : environ 180–220 personnes, typiquement 800–1 400 instances, **plafond dur 2 500**.

## Points d'intégration

Fichier à copier dans `macos/Sources/Pong3D/` :

- `SectionFoule.swift` — `final class SectionFoule: PongSection`

Propriétés du protocole :

- `id` = `"03-foule"`
- `replaces` = `["crowd"]` — l'intégrateur coupe déjà la foule d'origine dans `appendArenaRoom` lorsque cette clé est présente (`builtinCrowd`). Les bancs et le mur restent.
- `setup` : succès immédiat, aucun tampon Metal propre (on écrit dans les lots partagés).
- `append` : construit ou réutilise la liste de spectateurs si l'arène / la graine change, ajoute cubes opaques, sphères éclairées (têtes) et lueurs (drapeaux, confettis). Applique `c.place` pour le glissement d'arènes.

Aucune méthode `draw*` ni `recolorTable` n'est requise. Aucun `.metal`. Aucune modification du cœur C.

## Comment activer

1. Copier `SectionFoule.swift` dans `macos/Sources/Pong3D/` (SwiftPM l'inclut tout seul).
2. Dans `PongSectionRegistry.make()` (`PongSections.swift`), dans l'ordre du contrat (02, 08, **03**, 04, 05, 06) :

```swift
s.append(SectionFoule())
```

3. Compiler avec `macos/build-wip.sh` ou `swift build -c release --product Pong3D` (l'intégrateur s'en charge). Ne pas lancer `macos/build.sh`.

Un `patch.diff` est fourni pour ces deux gestes (nouveau fichier + une ligne dans le registre). Il est facultatif au sens du contrat : l'intégrateur peut aussi copier le fichier et ajouter la ligne à la main. **Ne l'appliquez pas sur l'arbre principal sans relecture** ; un `--dry-run` a été fait depuis cette section.

Pour tester un point : `captures/debug-cmd.txt` avec `play` puis `point` (la foule doit réagir), et `arena N` (1…27) pour changer de salle / de couleurs.

## Limites

- Une seule arène à la fois via `SectionContext` (pendant le feuilletage, la foule suit `arena` / `arenaOffsetX` / `arenaAlpha` fournis). Ce n'est pas un second lot pour l'arène qui sort.
- Si `c.arena < 0`, rien n'est dessiné.
- Les « pancartes » sont des rectangles colorés, sans typographie (évite tout texte protégé).
- `makeSectionContext` est appelé par `Renderer.swift` mais, au moment de cette livraison, sa définition n'était pas encore dans l'arbre principal (travail en cours de l'intégrateur). La section elle-même n'y touche pas.

## Budget

| | Valeur |
|---|---|
| Instances max / image | 2 500 (contrat) |
| Passe propre | non, lots communs seulement |
| Allocations par image | aucune (`MTLBuffer`, fichier, `print`) |
| Recalcul de la foule | seulement si l'arène ou la graine change |
