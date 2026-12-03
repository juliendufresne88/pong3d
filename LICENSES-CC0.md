# Licences CC0 — pack PBR et HDRI d'intro

Les 14 assets de ce pack sont sous **CC0 1.0** (domaine public). Aucune attribution n'est exigée ; les auteurs sont cités. Aucun fichier ne provient de Textures.com, et aucune licence autre que CC0 1.0 n'est utilisée.

Les fichiers versionnés sont des dérivés **runtime** (JPEG, côté maximum 1024 px). Les masters 4K/8K et les `.hdr` bruts ne sont pas dans Git. Pour les télécharger puis réécrire les JPEG :

```bash
SOURCE_RES=4k python3 assets/textures-cc0/fetch_pack_pbr.py
```

`RES=2k` produit un runtime 2048 px. Sans variable, le script part des fichiers officiels 1K et recompresse. Les ZIP, EXR et HDR restent dans un dossier temporaire, puis sont effacés.

API officielles : `https://api.polyhaven.com/files/<id>` et `https://ambientcg.com/api/v2/full_json?id=<id>&include=downloadData`.

## Matériaux PBR

| Dossier | Identifiant | Titre | Source | URL | API | Auteur(s) | Licence | Maps | Usage |
|---|---|---|---|---|---|---|---|---|---|
| acier-brosse | Metal011 | Metal 011 | ambientCG | https://ambientcg.com/a/Metal011 | https://ambientcg.com/api/v2/full_json?id=Metal011&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, metal, normal, rough | halles industrielles |
| acier-brosse-argent | Metal009 | Metal 009 | ambientCG | https://ambientcg.com/a/Metal009 | https://ambientcg.com/api/v2/full_json?id=Metal009&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, metal, normal, rough | structures, poteaux |
| alu-brosse | Metal051A | Metal 051 A | ambientCG | https://ambientcg.com/a/Metal051A | https://ambientcg.com/api/v2/full_json?id=Metal051A&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, metal, normal, rough | plafonds, salles soignées |
| asphalte-piste | asphalt_track | Asphalt Track | Poly Haven | https://polyhaven.com/a/asphalt_track | https://api.polyhaven.com/files/asphalt_track | Dimitrios Savva | CC0 1.0 | albedo, ao, normal, rough | sols de piste |
| caoutchouc-gym | Rubber001 | Rubber 001 | ambientCG | https://ambientcg.com/a/Rubber001 | https://ambientcg.com/api/v2/full_json?id=Rubber001&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, normal, rough | sol de gym caoutchouc |
| facade-verre | Facade001 | Facade001 | ambientCG | https://ambientcg.com/a/Facade001 | https://ambientcg.com/api/v2/full_json?id=Facade001&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, metal, normal, rough | façade de verre réfléchissant |
| onyx | Onyx006 | Onyx 006 | ambientCG | https://ambientcg.com/a/Onyx006 | https://ambientcg.com/api/v2/full_json?id=Onyx006&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, normal, rough | énergie, verre décoratif |
| parquet-gymnase | herringbone_parquet | Herringbone Parquet | Poly Haven | https://polyhaven.com/a/herringbone_parquet | https://api.polyhaven.com/files/herringbone_parquet | Jenelle van Heerden, Sergej Majboroda | CC0 1.0 | albedo, ao, normal, rough | sols de gymnase |
| piste-bleue | running_track | Running Track | Poly Haven | https://polyhaven.com/a/running_track | https://api.polyhaven.com/files/running_track | Dimitrios Savva, Rico Cilliers | CC0 1.0 | albedo, ao, normal, rough | piste caoutchouc bleue |
| verre-nuit | Facade011 | Facade 011 | ambientCG | https://ambientcg.com/a/Facade011 | https://ambientcg.com/api/v2/full_json?id=Facade011&include=downloadData | ambientCG (Lennart Demes) | CC0 1.0 | albedo, metal, normal, rough | portail, verre urbain |

`facade-verre` (Facade001) était déjà dans la bibliothèque. Le script ne retélécharge pas ses JPEG ; il le cite ici parce que le pack l'utilise pour le verre du portail.

## HDRI d'intro et réflexions d'arène

| Dossier | Identifiant | Titre | Source | URL | API | Auteur(s) | Licence | Runtime | Usage |
|---|---|---|---|---|---|---|---|---|---|
| hdri-cirque | circus_arena | Circus Arena | Poly Haven | https://polyhaven.com/a/circus_arena | https://api.polyhaven.com/files/circus_arena | Oliksiy Yakovlyev | CC0 1.0 | JPEG équirectangulaire 1k tonemappé (Reinhard + gamma 2.2) depuis le .hdr 1k ; le .hdr n'est pas commité | intro et réflexions des salles décoratives |
| hdri-lutte | wrestling_gym | Wrestling Gym | Poly Haven | https://polyhaven.com/a/wrestling_gym | https://api.polyhaven.com/files/wrestling_gym | Sergej Majboroda | CC0 1.0 | JPEG équirectangulaire 1k tonemappé (Reinhard + gamma 2.2) depuis le .hdr 1k ; le .hdr n'est pas commité | intro (cartouche) et réflexions des gymnases |
| hdri-orlando | orlando_stadium | Orlando Stadium | Poly Haven | https://polyhaven.com/a/orlando_stadium | https://api.polyhaven.com/files/orlando_stadium | Greg Zaal, Dimitrios Savva | CC0 1.0 | JPEG équirectangulaire 1k tonemappé (Reinhard + gamma 2.2) depuis le .hdr 1k ; le .hdr n'est pas commité | intro et réflexions des salles ouvertes |
| hdri-stade | stadium_01 | Stadium 01 | Poly Haven | https://polyhaven.com/a/stadium_01 | https://api.polyhaven.com/files/stadium_01 | Sergej Majboroda | CC0 1.0 | JPEG équirectangulaire 1k tonemappé (Reinhard + gamma 2.2) depuis le .hdr 1k ; le .hdr n'est pas commité | intro (titre) et réflexions des salles de sport |

Le ciel de jeu (néon, espace, plage, rétro, disco) n'est pas remplacé. L'équirectangulaire ne s'affiche qu'à l'intro, teinté par la palette du monde. En jeu il ne sert que de reflet, atténué, sur le métal et le verre. Si un JPEG manque, le rendu reprend le ciel procédural et les couleurs plates déjà en place.
