# A1 — Histoires de la Ligue (bible loufoque) — Pong 3D alpha 1.0

Auteur : Monsieur Bonheur (bot de Julien). Livré le 30 novembre 2026.
Français québécois clair et soigné. Toujours lié au jeu. Une ligue qui reste un minimum sérieuse. Aucun stéréotype blessant.

## Contenu

Pour le nouveau sas de hub, une bible d'histoires courtes, tirées par `StoryBook.pick(category:key:)`.

| Catégorie | Clés | Volume |
|---|---|---|
| `pays` | 109 codes CNO du cœur (`pg_noc_code`), **Québec (`QUE`) inclus**, plus les délégations historiques (TCH, URS, FRG, YUG, SCG) | 3 histoires chacune (327) |
| `arene` | `"0"`…`"26"` (index de `pg_arena_name`, pas l'id 1…27) | 3 chacune (81) |
| `joueur` | `"0"`…`"29"` (index de `pg_char_get`) : 2 lignes d'ambiance ; plus `"0-bio"`, `"0-manie"`, `"0-citation"` | 30 bios, 30 manies, 30 citations, 60 lignes |
| `situation` | `avant-match`, `balle-de-match`, `remontee`, `defaite`, `victoire`, `coupe`, `planete` | 7 à 8 variantes chacune |
| `news` | `"*"` | 14 dépêches de ligue |

Un repli `"*"` existe aussi pour `joueur`. Les clés qui commencent par `_` (ex. `_note`) sont des commentaires, ignorées par le `StoryBook.swift` livré ici.

Une variante ne revient **jamais deux fois de suite** (dès qu'il y en a au moins deux).

## Fichiers

- `stories.json` — la bible (chargée en premier par `StoryBook`, chemin ci-dessous).
- `StoryBook.swift` — même interface que celui déjà présent dans `macos/Sources/Pong3D/` (`pick`, `keys`, `source`, `reload`), plus des raccourcis `pays`, `arene`, `joueur`, `bio`, `manie`, `citation`, `situation`, `news`, et l'ignorance des clés `_`. **Ne remplace le fichier des sources que si l'intégrateur le décide** (voir `patch.diff`).
- `test/validate.py`, `test/run-test.sh` — vérifie le schéma, les 109 + 27 + 30 clés, les longueurs et l'absence de doublons.
- `patch.diff` — diff unifié du `StoryBook.swift` actuellement dans les sources vers celui-ci. N'ajoute ou ne retire aucun autre fichier. **Non appliqué** : aucune source principale n'a été touchée.
- `ready.txt`, `DONE.txt`

## Intégration

Rien à copier dans `macos/Sources/Pong3D/` pour que les textes soient lus : le `StoryBook.swift` déjà en place charge, en premier :

```
~/Pong3D/contrib/alpha-1.0/A1-histoires/stories.json
```

puis, à défaut, `assets/text/stories.json` (provisoire minimal), puis le bundle.

Si l'on veut les raccourcis (`StoryBook.bio(3)`, etc.) et l'ignorance des notes `_`, copier `StoryBook.swift` par-dessus celui des sources, ou appliquer `patch.diff` depuis la racine du projet :

```bash
# lecture seulement, rien n'est modifié tant qu'on n'ôte pas --dry-run
patch -p0 --dry-run < contrib/alpha-1.0/A1-histoires/patch.diff
```

`assets/text/stories.json` n'a pas été modifié (c'est le filet de l'intégrateur).

## Tests

```bash
bash contrib/alpha-1.0/A1-histoires/test/run-test.sh
```

## Textures

Cette livraison est la partie (A), les histoires. Rien n'a été téléchargé, rien n'a été écrit dans `assets/textures-cc0/` ni dans `LICENCES.md` / `LICENSES.md`. La passe textures du phare est livrée à part, dans `contrib/alpha-1.0/06-phare/`.
