# Bibliothèque de textures CC0 — Pong 3D alpha 1.0

Matériaux PBR (Poly Haven + ambientCG, tous CC0 1.0), JPEG 1K : `albedo.jpg`, `normal.jpg` (OpenGL, Y+),
`rough.jpg`, `ao.jpg` si la source en a, `metal.jpg` pour les métaux et le verre, `opacity.jpg` (filet).
Crédits : `LICENSES.md` et, pour le pack sols / métal / verre / HDRI, `LICENSES-CC0.md` à la racine.
Les HDRI d'intro sont à côté, dans `assets/hdri-cc0/<nom>/latlong.jpg` (JPEG tonemappé, pas de `.hdr` dans Git).

## API Swift (macos/Sources/Pong3D/TextureLibrary.swift)
    let m = TextureLibrary.material("bois-parquet")   // PongMaterial, jamais nil
    m.bind(enc)                    // fragment textures 0 albedo, 1 normal, 2 rough, 3 ao
    enc.setFragmentSamplerState(TextureLibrary.sampler, index: 0)
    m.isFallback / m.source        // vrai si repli (alias, mot-clé ou procédural neutre)
    TextureLibrary.names           // matériaux présents
    TextureLibrary.hdri("hdri-stade") // nil si le JPEG manque → ciel procédural
    TextureLibrary.credits         // lignes pour l'écran CREDITS
Repli : nom exact → alias des listes de souhaits → mot-clé (bois, beton, metal, tissu, brique, cuir, sable, verre…) → gris neutre.
Les textures sont chargées à la demande, avec mipmaps, en mémoire privée GPU (cache par nom).

## Ajouter un matériau
Ajoutez une ligne dans `materiaux.txt` ou dans votre `textures-wishlist.txt` :
    mon-nom   polyhaven:<id>     usage        (ou ambientcg:<AssetId>)
    souhait -> materiau-existant               (simple alias)
puis `python3 assets/textures-cc0/fetch.py` (s'arrête sous 20 Go libres ; RES=2k possible).
Le pack sols sportifs, métal brossé, verre et HDRI d'intro se régénère avec
`python3 assets/textures-cc0/fetch_pack_pbr.py` (`SOURCE_RES=4k` rééchantillonne les masters, sans les committer).
Listes lues : A2-ville-aretes, A3-arenes-tables-x2, 06-phare, A1-histoires (textures-wishlist.txt), et `aliases.txt`.
