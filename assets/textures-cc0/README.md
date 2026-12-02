# Bibliothèque de textures CC0 — Pong 3D alpha 1.0

63 matériaux PBR (Poly Haven + ambientCG, tous CC0 1.0), 1k JPG : `albedo.jpg`, `normal.jpg` (OpenGL, Y+),
`rough.jpg`, `ao.jpg` (58/63), `opacity.jpg` (filet). Crédits complets : `LICENSES.md` ; métadonnées : `index.json`.

## API Swift (macos/Sources/Pong3D/TextureLibrary.swift)
    let m = TextureLibrary.material("bois-parquet")   // PongMaterial, jamais nil
    m.bind(enc)                    // fragment textures 0 albedo, 1 normal, 2 rough, 3 ao
    enc.setFragmentSamplerState(TextureLibrary.sampler, index: 0)
    m.isFallback / m.source        // vrai si repli (alias, mot-clé ou procédural neutre)
    TextureLibrary.names           // matériaux présents
    TextureLibrary.credits         // lignes pour l'écran CREDITS
Repli : nom exact → alias des listes de souhaits → mot-clé (bois, beton, metal, tissu, brique, cuir, sable, verre…) → gris neutre.
Les textures sont chargées à la demande, avec mipmaps, en mémoire privée GPU (cache par nom).

## Ajouter un matériau
Ajoutez une ligne dans `materiaux.txt` ou dans votre `textures-wishlist.txt` :
    mon-nom   polyhaven:<id>     usage        (ou ambientcg:<AssetId>)
    souhait -> materiau-existant               (simple alias)
puis `python3 assets/textures-cc0/fetch.py` (sur le Mac ; s'arrête sous 20 Go libres ; RES=2k possible).
Listes lues : A2-ville-aretes, A3-arenes-tables-x2, 06-phare, A1-histoires (textures-wishlist.txt).
