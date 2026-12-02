# 06-phare — Textures de la tour (alpha 1.0) — Pong 3D

Auteur : Monsieur Bonheur, 30 novembre 2026.
Remplace la livraison `contrib/sections-20261130/06-phare` (non modifiée, aucun `.bak` n'a été nécessaire).
Même classe `SectionPhare`, même id `06-phare`, même faisceau volumétrique, même bloom, mêmes réglages
de puissance (plein au menu / démarrage, ~22 % en partie, éblouissement plafonné à l'écran de fin).

## Textures, sans rien télécharger

La tour ajoutée par cette section (toutes les arènes **sauf** 23, 24 et 26, déjà équipées par
`RegionScenery`) n'est plus un empilement de cubes unis. Chaque partie demande un matériau par
**nom logique**, listé dans `textures-wishlist.txt` :

| Nom demandé | Usage | Look souhaité |
|---|---|---|
| `phare_pierre` | fût / bande claire | pierre rustique claire, un peu usée |
| `phare_bande` | ceinture colorée | brique ou peinture rouge, teintée par l'arène |
| `phare_lanterne` | chambre de lampe | verre un peu chaud, reflets |
| `phare_metal` | galerie, ferrures | plaque métallique usée |
| `phare_toit` | chapeau de la lanterne | tôle |
| `phare_porte` | porte au pied | planches foncées |

L'appel se fait uniquement via `TextureLibrary.material("nom")`, et **seulement** dans
`PhareTextureHook.swift`. Si le nom n'existe pas (ou si la bibliothèque rend son repli plat),
le phare utilise **son propre repli procédural** (128², pierre, brique, verre, métal, bois),
plus typé qu'un gris uniforme.

**Rien n'a été téléchargé, rien n'a été écrit dans `assets/textures-cc0/` ni dans
`LICENCES.md` / `LICENSES.md`.** Les correspondances `souhait -> matériau` visent les dossiers
déjà prévus par l'intégrateur (`pierre`, `brique-rouge`, `facade-verre`, `metal-plaque`,
`metal-tole`, `bois-vieux`).

## Comment ça compile sans TextureLibrary

`SectionPhare.swift` et `PhareTextures.swift` ne citent **pas** le type `TextureLibrary`.
Ils compilent donc dans une cible qui n'a pas encore `TextureLibrary.swift`.

Au `setup`, `PhareMats.bindLibrary` cherche le symbole C `phare_bind_texture_library`
(dlsym). Ce symbole n'existe que si l'on compile aussi `PhareTextureHook.swift`, qui, lui,
appelle `TextureLibrary.configure` et `TextureLibrary.material`.

| Fichiers dans la cible | Résultat |
|---|---|
| `SectionPhare.swift` + `PhareTextures.swift` seulement | faisceau + tour procédurale, ça compile |
| les deux, plus `PhareTextureHook.swift` **et** `TextureLibrary.swift` | tour habillée par la bibliothèque CC0, repli procédural si un nom manque |
| hook sans `TextureLibrary.swift` | **ne compile pas** — ne pas copier le hook dans ce cas |

Si la passe texturée échoue à la compilation Metal, la section reste valide : le faisceau
fonctionne, et la tour retombe sur les cubes unis du lot commun (comme avant).

## Fichiers

- `SectionPhare.swift` — section (faisceau, bloom, branchement de la tour texturée)
- `PhareTextures.swift` — **nouveau** : matériaux, repli procédural, passe opaque, nuanceur
- `PhareTextureHook.swift` — **nouveau**, optionnel : pont vers `TextureLibrary`
- `textures-wishlist.txt` — noms, usage, look, aliases
- `test/run-test.sh`, `test/validate.py` — format de la liste de souhaits
- `patch.diff` — depuis les sources actuelles : remplace `SectionPhare.swift`, ajoute les deux nouveaux fichiers. Aucune autre source, le registre est inchangé.
- `ready.txt`, `DONE.txt`

## Intégration

Copier `SectionPhare.swift` et `PhareTextures.swift` dans `macos/Sources/Pong3D/`.
Si `TextureLibrary.swift` est déjà dans la cible (c'est le cas dans l'arbre actuel), copier
aussi `PhareTextureHook.swift`. Ou, depuis la racine :

```bash
patch -p0 --dry-run < contrib/alpha-1.0/06-phare/patch.diff
# puis, si le sec est bon, sans --dry-run
```

Compiler la version de travail (`bash macos/build-wip.sh`), **pas** `macos/build.sh`.
Ne pas lancer le jeu tant que ce n'est pas demandé.

Aucun changement d'interface C. `replaces` reste vide. Budget d'instances du lot commun :
la tour texturée n'y consomme plus ses 7 cubes (seulement les lueurs). La passe propre
dessine au plus 7 cubes, 6 appels, aucune allocation par image (3 tampons tournants).

Les phares déjà présents aux arènes 23, 24 et 26 restent ceux de `RegionScenery` :
cette section ne les redessine pas. La liste de souhaits note le même habillage, si
l'intégrateur veut un jour les y appliquer.

## Tests

```bash
bash contrib/alpha-1.0/06-phare/test/run-test.sh
```
