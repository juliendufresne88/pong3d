# Section 06 — Phare (faisceau volumétrique et bloom)

Monsieur Bonheur, 30 novembre 2026.

Lumière tournante type phare : un **cône volumétrique** réel (marche de rayons
dans le volume, diffusion avant de Henyey-Greenstein, poussière procédurale)
et un **bloom beaucoup plus fort** que les lueurs actuelles (cœur chaud,
couronne, brume, stries anamorphiques, éblouissement quand le faisceau vise
la caméra). Tout est procédural : aucun fichier image, aucune licence tierce.

## Intégration

1. Copier `SectionPhare.swift` dans `macos/Sources/Pong3D/`.
   (SwiftPM ramasse tout seul les `.swift` de ce dossier ; rien à ajouter
   dans `Package.swift`.)
2. Appliquer `patch.diff`, ou ajouter à la main une ligne dans
   `PongSectionRegistry.make()`, juste après le commentaire `// [06-phare]`
   déjà prévu :

   ```swift
   s.append(SectionPhare())
   ```

   L'ordre du registre prévu par le contrat : 02-arenes, 08-tables, 03-foule,
   04-etoiles, 05-ville, **06-phare**.
3. Compiler la version de travail (`bash macos/build-wip.sh`), **pas**
   `macos/build.sh`. Ne pas lancer le jeu tant que ce n'est pas demandé.

**Aucun changement d'interface C** (`pong3d.h` inchangé). Aucun `.metal` à
ajouter : les nuanceurs sont des chaînes Swift compilées à l'exécution, comme
le reste du rendu.

`replaces` est vide : le décor `RegionScenery` n'est pas coupé. Dans les
arènes qui ont déjà un phare (Nouvelle-Écosse 23, Nouveau-Brunswick 24,
Terre-Neuve 26), le faisceau et le bloom s'accrochent **exactement** à la
lanterne existante (même position, même vitesse `time * 1,6`). Ailleurs, une
petite tour procédurale est ajoutée un peu plus loin, à droite du terrain
(`hasTower`).

## Passe et budget

- `append` : au plus **50 instances** (tour : 7 cubes + 2 ou 3 sphères de
  lueur + une tache au sol si le faisceau touche le plancher).
- `drawAdditive` : **une passe** pour le cône volumétrique, puis un dessin
  instancié de 6 quads de bloom (même encodeur, additif, profondeur en lecture,
  faces arrière du cône seulement pour la marche de volume).
- Aucune allocation de `MTLBuffer` par image, aucun `print` par image.

## Paramètres (`PhareParams` dans `SectionPhare.swift`)

| Constante | Défaut | Rôle |
|---|---|---|
| `vitesse` | 1,6 rad/s | Rotation, identique au décor existant |
| `pitch` | −0,16 rad (≈ −9°) | Léger plongeon pour balayer le terrain |
| `demiAngle` | 0,180 rad (≈ 10,3°) | Ouverture du cône |
| `longueur` | 34 | Portée du faisceau |
| `densite` | 2,35 | Densité de diffusion dans le volume |
| `phaseG` | 0,78 | Henyey-Greenstein (diffusion vers l'avant) |
| `poussiere` | 0,42 | Variation procédurale le long du rayon |
| `intensiteFaisceau` | 2,8 | Gain du cône |
| `intensiteBloom` | 5,4 | Gain du halo (volontairement fort) |
| `rayonBloom` | 2,4 | Taille de base du halo, à la lanterne |
| `anamorphique` | 3,6 | Étirement horizontal des stries |

La couleur se teinte un peu selon le monde (or chaud par défaut, plus bleu
dans Espace, coucher de soleil à la Plage, accent en Néon / Disco). La
pulsation musique (`beat`) anime légèrement la densité. Pendant le
feuilletage d'arènes, `c.place` et `arenaAlpha` / `arenaOffsetX` sont
respectés.

Si `setup` échoue (nuanceur refusé), la section s'ignore d'elle-même et le
jeu continue sans phare.

## Limites

- Le volume n'échantillonne pas le tampon de profondeur (même encodeur, la
  cible de profondeur n'est pas lisible en texture). Le cône est tout de
  même testé en profondeur : ce qui est derrière la table ou une raquette
  disparaît, mais le volume ne se « recoupe » pas finement à l'intérieur
  d'un objet.
- Le bâton rotatif déjà dessiné par `RegionScenery.lighthouse` reste en
  place (on ne touche pas à ce fichier). Le cône volumétrique le recouvre
  largement.
- Le bloom est un halo additif autour de la lanterne, pas un flou
  post-process de toute l'image (interdit par le contrat : une seule
  passe, même encodeur).

## Licence

Code original, procédural, aucune texture, aucune police, aucun média
externe. Rien à reporter dans `assets/LICENCES-textures.txt`.
