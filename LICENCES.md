# Pong 3D — licences des ressources (v2)

## Polices (assets/fonts/)

| Fichier | Police | Licence | Titulaire |
|---|---|---|---|
| Audiowide-Regular.ttf | Audiowide (titres) | SIL Open Font License 1.1 (OFL-Audiowide.txt) | © 2012 Brian J. Bonislawsky, Astigmatic (AOETI). Nom de police réservé : « Audiowide » |
| Exo2.ttf | Exo 2, variable (texte, graisse 600) | SIL Open Font License 1.1 (OFL-Exo2.txt) | © 2013 The Exo 2 Project Authors |

Source : dépôt officiel github.com/google/fonts (dossiers ofl/audiowide et ofl/exo2).
L'OFL permet d'utiliser, d'intégrer et de redistribuer les polices avec le jeu (même
commercialement), à condition de garder le texte de licence avec les fichiers, de ne
pas vendre les polices seules et de ne pas publier de version modifiée sous le nom
réservé. build.sh copie les polices ET leurs licences dans Contents/Resources/fonts/.

## Musique et effets sonores

Aucun fichier audio. Toute la musique et tous les effets sont synthétisés en temps réel
par core/src/audio.c (oscillateurs sinus / carré / triangle / dent de scie, bruit filtré).
Les thèmes des 5 mondes (gammes, suites d'accords, rythmes) ont été écrits pour ce jeu et
les mélodies sont générées par un hachage déterministe : aucune œuvre existante n'est
reprise, aucun échantillon. Musique originale de l'équipe Pong 3D.

## Drapeaux des 109 nations (core/src/flags_atlas.c)

Source : fichiers SVG de construction publiés sur Wikimedia Commons, listés dans
`tools/build_flag_atlas.py` (même ordre que `core/src/noc.c`). Les drapeaux
nationaux et la plupart de ces SVG sont dans le domaine public (géométrie
officielle, seuil d'originalité). Commons rappelle toutefois que l'usage d'un
drapeau peut être encadré par le droit des marques ou des règles d'insignes,
indépendamment du droit d'auteur. Le Canada, par exemple, est domaine public
au Canada, avec une mention d'insigne et de marque. L'atlas rasterisé est un
dérivé de ces SVG, proportions conservées. Régénération :
`python3 tools/build_flag_atlas.py`.
