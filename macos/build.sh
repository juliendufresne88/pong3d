#!/bin/bash
# Construit Pong 3D.app sans ouvrir Xcode.
# Prérequis : Xcode Command Line Tools (swiftc + Metal).
# L'ancienne application n'est jamais effacée : elle est déplacée dans
# macos/.previous-builds/ (une copie déjà ouverte continue de tourner).
#
# Le paquet emporte textures PBR, hdri-cc0, planète, étiquettes de boissons,
# textes, intro, icône et polices. Si `xcrun metal` est là, les nuanceurs
# deviennent default.metallib. Release par défaut ; `macos/build.sh debug`
# (ou PONG3D_CONFIG=debug) produit le même bundle à partir du binaire Debug.
# La garde de nom bloque le build si le terme interdit est dans le code ou les textes.
# La signature ad hoc est ensuite contrôlée par codesign --verify --deep --strict.
# Toutes les ressources sont copiées AVANT la signature. Rien n'est ajouté après.
set -euo pipefail

ROOT="$(cd "$(dirname "${BASH_SOURCE[0]}")/.." && pwd)"

# Échoue si le terme interdit apparaît dans le code ou les textes (pas les binaires).
reject_forbidden_studio() {
    local needle hits names
    needle=$(printf '%s%s' 'kra' 'ken')
    if [ "$#" -eq 0 ]; then
        set -- .
    fi
    hits=$(grep -rInI -F -i \
        --exclude-dir='.git' --exclude-dir='.build' --exclude-dir='build' \
        --exclude-dir='.previous-builds' \
        --include='*.swift' --include='*.c' --include='*.h' --include='*.m' --include='*.mm' \
        --include='*.cpp' --include='*.hpp' --include='*.metal' \
        --include='*.txt' --include='*.md' --include='*.json' --include='*.plist' \
        --include='*.py' --include='*.sh' --include='CMakeLists.txt' \
        -e "$needle" "$@" | grep -v -e '/macos/build.sh:' -e '^macos/build.sh:' || true)
    if [ -n "$hits" ]; then
        printf 'garde de nom : terme interdit dans le code ou les textes\n%s\n' "$hits" >&2
        exit 1
    fi
    names=$(find "$@" \( -path '*/.git' -o -path '*/.build' -o -path '*/.previous-builds' -o -path '*/build' \) -prune -o -iname "*${needle}*" -print 2>/dev/null || true)
    if [ -n "$names" ]; then
        printf 'garde de nom : terme interdit dans un nom de fichier\n%s\n' "$names" >&2
        exit 1
    fi
}

copy_tree() {
    local src="$1" dst="$2"
    if [ ! -d "$src" ]; then
        printf 'ressource manquante : %s\n' "$src" >&2
        exit 1
    fi
    mkdir -p "$dst"
    cp -R "$src"/. "$dst"/
}

package_resources() {
    local app="$1"
    local res="$app/Contents/Resources"
    local name
    copy_tree "$ROOT/assets/fonts" "$res/fonts"
    copy_tree "$ROOT/assets/textures-cc0" "$res/textures-cc0"
    copy_tree "$ROOT/assets/hdri-cc0" "$res/hdri-cc0"
    copy_tree "$ROOT/assets/planete" "$res/planete"
    copy_tree "$ROOT/assets/drinks" "$res/drinks"
    copy_tree "$ROOT/assets/text" "$res/text"
    if [ -d "$ROOT/assets/audio" ]; then
        copy_tree "$ROOT/assets/audio" "$res/audio"
    fi
    if [ ! -f "$ROOT/assets/icon/AppIcon.icns" ]; then
        printf 'ressource manquante : assets/icon/AppIcon.icns\n' >&2
        exit 1
    fi
    cp "$ROOT/assets/icon/AppIcon.icns" "$res/AppIcon.icns"
    if [ -f "$ROOT/assets/LICENCES-textures.txt" ]; then
        cp "$ROOT/assets/LICENCES-textures.txt" "$res/LICENCES-textures.txt"
    fi
    if [ -d "$ROOT/contrib/alpha-1.0/A5-ciel-espace-x2/textures" ]; then
        copy_tree "$ROOT/contrib/alpha-1.0/A5-ciel-espace-x2/textures" "$res/A5-ciel-espace"
    fi
    # Cartouche d'intro : les quatre HDRI, aussi sous Resources/intro.
    mkdir -p "$res/intro"
    for name in hdri-lutte hdri-cirque hdri-stade hdri-orlando; do
        copy_tree "$ROOT/assets/hdri-cc0/$name" "$res/intro/$name"
    done
    cp "$ROOT/assets/hdri-cc0/index.json" "$res/intro/index.json"
    local required=(
        "$res/fonts/Audiowide-Regular.ttf"
        "$res/fonts/Exo2.ttf"
        "$res/textures-cc0/index.json"
        "$res/textures-cc0/aliases.txt"
        "$res/hdri-cc0/index.json"
        "$res/hdri-cc0/hdri-stade/latlong.jpg"
        "$res/hdri-cc0/hdri-cirque/latlong.jpg"
        "$res/hdri-cc0/hdri-lutte/latlong.jpg"
        "$res/hdri-cc0/hdri-orlando/latlong.jpg"
        "$res/planete/terre-3840.jpg"
        "$res/planete/terre-2048.jpg"
        "$res/planete/lumieres-nuit-2048.jpg"
        "$res/drinks/label-gatorade.png"
        "$res/drinks/label-sport.png"
        "$res/text/stories.json"
        "$res/text/briefing_fr.txt"
        "$res/audio/manifest.txt"
        "$res/audio/sfx/manifest_sfx.json"
        "$res/audio/sfx/pong3d/frappe_raquette.wav"
        "$res/audio/sfx/commun/menu_selection.wav"
        "$res/audio/sfx/nibbles3d/pomme_collecte.wav"
        "$res/intro/hdri-stade/latlong.jpg"
        "$res/intro/hdri-cirque/latlong.jpg"
        "$res/intro/hdri-lutte/latlong.jpg"
        "$res/intro/hdri-orlando/latlong.jpg"
        "$res/intro/index.json"
        "$res/AppIcon.icns"
    )
    local f
    for f in "${required[@]}"; do
        if [ ! -f "$f" ]; then
            printf 'paquet incomplet : %s\n' "$f" >&2
            exit 1
        fi
    done
    reject_forbidden_studio "$res/text" "$res/hdri-cc0" "$res/intro" "$res/textures-cc0" "$res/planete" "$res/drinks" "$res/fonts"
}

extract_metal_sources() {
    local out="$1"
    python3 - "$ROOT" "$out" <<'PY'
import pathlib, re, sys
repo = pathlib.Path(sys.argv[1])
root = repo / "macos" / "Sources" / "Pong3D"
out = pathlib.Path(sys.argv[2])
out.mkdir(parents=True, exist_ok=True)

def swift_blocks(text):
    start = 0
    while True:
        a = text.find('"""', start)
        if a < 0:
            return
        b = text.find('"""', a + 3)
        if b < 0:
            return
        yield text[a + 3:b]
        start = b + 3

def named_block(path, marker):
    text = path.read_text(encoding="utf-8")
    i = text.find(marker)
    if i < 0:
        sys.exit(f"bloc introuvable : {marker} dans {path.name}")
    a = text.find('"""', i)
    b = text.find('"""', a + 3)
    if a < 0 or b < 0:
        sys.exit(f"chaîne Metal incomplète dans {path.name}")
    return text[a + 3:b]

detail = (root / "CharacterDetail.swift").read_text(encoding="utf-8")

def const_float(name):
    m = re.search(rf"static let {name}: Float = ([0-9.]+)", detail)
    if not m:
        sys.exit(f"constante CharacterDetail.{name} introuvable")
    return m.group(1)

def const_int(name):
    m = re.search(rf"static let {name} = ([0-9]+)", detail)
    if not m:
        sys.exit(f"constante CharacterDetail.{name} introuvable")
    return int(m.group(1))

# Même résolution que le compilateur Swift au lancement : le .metallib doit
# contenir les valeurs déjà interpolées, pas le texte \(...).
replacements = {
    r"\(FouleFaceShader.metal)": named_block(root / "FouleFaces.swift", "static let metal"),
    r"\(CharacterDetail.Leather.roughness)": const_float("roughness"),
    r"\(CharacterDetail.Leather.creaseRoughness)": const_float("creaseRoughness"),
    r"\(CharacterDetail.Leather.specularF0)": const_float("specularF0"),
    r"\(CharacterDetail.Leather.metalness)": const_float("metalness"),
    r"\(Float(CharacterDetail.ballSliceCount - 1))": str(float(const_int("ballSliceCount") - 1)),
    r"\(Float(CharacterDetail.sliceCount - 1))": str(float(const_int("sliceCount") - 1)),
}

def expand(body, filename):
    for needle, value in replacements.items():
        body = body.replace(needle, value)
    if "\\(" in body:
        sys.exit(f"interpolation Swift non résolue dans {filename}")
    return body

n = 0
for p in sorted(root.glob("*.swift")):
    text = p.read_text(encoding="utf-8")
    for body in swift_blocks(text):
        if "#include <metal_stdlib>" not in body:
            continue
        body = expand(body, p.name)
        lines = body.split("\n")
        if lines and lines[0] == "":
            lines = lines[1:]
        if lines and lines[-1].strip() == "":
            lines = lines[:-1]
        indents = [len(ln) - len(ln.lstrip(" ")) for ln in lines if ln.strip()]
        cut = min(indents) if indents else 0
        ded = "\n".join((ln[cut:] if ln.startswith(" " * cut) else ln) for ln in lines) + "\n"
        (out / f"{p.stem}-{n:02d}.metal").write_text(ded, encoding="utf-8")
        n += 1
if n == 0:
    sys.exit("aucun nuanceur Metal extrait")
print(f"nuanceurs extraits : {n}")
PY
}

compile_metallib() {
    local res="$1"
    if ! command -v xcrun >/dev/null 2>&1 || ! xcrun --find metal >/dev/null 2>&1; then
        echo "xcrun metal absent : default.metallib non produit (nuanceurs compilés au lancement)"
        return 0
    fi
    local tmp
    tmp="$(mktemp -d)"
    extract_metal_sources "$tmp"
    local f airs=()
    shopt -s nullglob
    local files=("$tmp"/*.metal)
    shopt -u nullglob
    if [ "${#files[@]}" -eq 0 ]; then
        printf 'compilation .metallib : aucun .metal\n' >&2
        exit 1
    fi
    for f in "${files[@]}"; do
        xcrun metal -c "$f" -o "${f%.metal}.air"
        airs+=("${f%.metal}.air")
    done
    xcrun metallib "${airs[@]}" -o "$res/default.metallib"
    rm -rf "$tmp"
    if [ ! -f "$res/default.metallib" ]; then
        printf 'compilation .metallib échouée\n' >&2
        exit 1
    fi
    echo "default.metallib prêt ($(wc -c < "$res/default.metallib") octets)"
}

sign_and_verify() {
    local app="$1"
    if ! command -v codesign >/dev/null 2>&1; then
        printf 'codesign introuvable : codesign --verify --deep --strict impossible\n' >&2
        exit 1
    fi
    xattr -cr "$app"
    # Signature ad hoc : chaque build change le cdhash, donc le pare-feu et
    # l'autorisation « Réseau local » sont redemandés. Pas de certificat
    # Developer ID dans ce dépôt. L'app n'est pas sandboxée.
    codesign --force --deep --sign - --identifier ca.crackheads.pong3d \
        --entitlements "$ROOT/macos/Pong3D.entitlements" "$app"
    codesign --verify --deep --strict "$app"
    echo "codesign --verify --deep --strict : OK"
}

main() {
    cd "$ROOT"
    reject_forbidden_studio
    local config="${PONG3D_CONFIG:-release}"
    if [ "${1:-}" = "debug" ] || [ "${1:-}" = "Debug" ]; then
        config="debug"
    elif [ "${1:-}" = "release" ] || [ "${1:-}" = "Release" ]; then
        config="release"
    fi
    if [ "$config" != "debug" ] && [ "$config" != "release" ]; then
        printf 'configuration inconnue : %s (release ou debug)\n' "$config" >&2
        exit 1
    fi
    swift build -c "$config" --product Pong3D
    local app="$ROOT/macos/Pong 3D.app"
    if [ -e "$app" ]; then
        mkdir -p "$ROOT/macos/.previous-builds"
        mv "$app" "$ROOT/macos/.previous-builds/Pong 3D-$(date +%Y%m%d-%H%M%S).app"
    fi
    mkdir -p "$app/Contents/MacOS" "$app/Contents/Resources"
    cp "$ROOT/.build/$config/Pong3D" "$app/Contents/MacOS/Pong-3D"
    cp "$ROOT/macos/Info.plist" "$app/Contents/Info.plist"
    chmod +x "$app/Contents/MacOS/Pong-3D"
    package_resources "$app"
    compile_metallib "$app/Contents/Resources"
    sign_and_verify "$app"
    echo "Application prête : $app"
    echo "Lancement : open \"$app\""
    echo "Banc : PONG3D_BENCH=1 \"$app/Contents/MacOS/Pong-3D\"  (JSONL sur stdout ; PONG3D_BENCH_OUT=chemin en plus)"
}

if [ "${BASH_SOURCE[0]}" = "$0" ]; then
    main "$@"
fi
