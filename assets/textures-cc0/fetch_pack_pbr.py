#!/usr/bin/env python3
"""Régénère le pack CC0 PBR + HDRI d'intro (Poly Haven et ambientCG uniquement).

Runtime commité : JPEG 1K (côté max = RES, défaut 1024). Les masters ne sont
pas versionnés. Pour rééchantillonner depuis les fichiers officiels 4K :

    SOURCE_RES=4k python3 assets/textures-cc0/fetch_pack_pbr.py

SOURCE_RES accepte 1k, 2k, 4k (HDRI Poly Haven : .hdr de cette taille, décodé
puis tonemappé en JPEG). Les ZIP / HDR / EXR restent dans un dossier temporaire.

Écrit :
  assets/textures-cc0/<dossier>/{albedo,normal,rough,ao,metal}.jpg
  assets/textures-cc0/index.json (entrées du pack fusionnées)
  assets/textures-cc0/LICENSES.md
  assets/textures-cc0/aliases.txt
  assets/hdri-cc0/<dossier>/latlong.jpg
  assets/hdri-cc0/index.json
  LICENSES-CC0.md
"""
import datetime, io, json, os, shutil, subprocess, sys, tempfile, zipfile

ROOT = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(ROOT, "..", ".."))
HDRI_ROOT = os.path.join(REPO, "assets", "hdri-cc0")
UA = "Pong3D-textures/1.0 (dev local)"
RES = os.environ.get("RES", "1k").lower()
SOURCE_RES = os.environ.get("SOURCE_RES", RES).lower()
MAX_SIDE = {"1k": 1024, "2k": 2048, "4k": 4096}.get(RES, 1024)
MAX_BYTES = 1_800_000
FORCE = os.environ.get("FORCE", "") == "1"

PBR = [
    ("acier-brosse-argent", "ambientcg", "Metal009", "acier argenté brossé", "structures, poteaux"),
    ("alu-brosse", "ambientcg", "Metal051A", "aluminium brossé circulaire", "plafonds, salles soignées"),
    ("acier-brosse", "ambientcg", "Metal011", "acier brossé", "halles industrielles"),
    ("verre-nuit", "ambientcg", "Facade011", "façade de verre de nuit", "portail, verre urbain"),
    ("onyx", "ambientcg", "Onyx006", "onyx / cristal", "énergie, verre décoratif"),
    ("parquet-gymnase", "polyhaven", "herringbone_parquet", "Herringbone Parquet", "sols de gymnase"),
    ("asphalte-piste", "polyhaven", "asphalt_track", "Asphalt Track", "sols de piste"),
    ("piste-bleue", "polyhaven", "running_track", "Running Track", "piste caoutchouc bleue"),
    ("caoutchouc-gym", "ambientcg", "Rubber001", "Rubber 001", "sol de gym caoutchouc"),
]
# Facade001 est déjà le dossier facade-verre (ne pas dupliquer les JPEG).
FACADE_EXISTING = {
    "folder": "facade-verre", "kind": "ambientcg", "id": "Facade001",
    "title": "Facade001", "use": "façade de verre réfléchissant",
}
HDRI = [
    ("hdri-stade", "stadium_01", "intro (titre) et réflexions des salles de sport"),
    ("hdri-orlando", "orlando_stadium", "intro et réflexions des salles ouvertes"),
    ("hdri-cirque", "circus_arena", "intro et réflexions des salles décoratives"),
    ("hdri-lutte", "wrestling_gym", "intro (cartouche) et réflexions des gymnases"),
]
ALIASES = [
    ("Metal009", "acier-brosse-argent"),
    ("Metal051A", "alu-brosse"),
    ("Metal011", "acier-brosse"),
    ("Facade001", "facade-verre"),
    ("Facade011", "verre-nuit"),
    ("Onyx006", "onyx"),
    ("herringbone_parquet", "parquet-gymnase"),
    ("asphalt_track", "asphalte-piste"),
    ("running_track", "piste-bleue"),
    ("Rubber001", "caoutchouc-gym"),
    ("stadium_01", "hdri-stade"),
    ("orlando_stadium", "hdri-orlando"),
    ("circus_arena", "hdri-cirque"),
    ("wrestling_gym", "hdri-lutte"),
]


def get(url):
    return subprocess.run(
        ["curl", "-sSfL", "--retry", "3", "--retry-delay", "2", "-A", UA, url],
        check=True, capture_output=True, timeout=300).stdout


def need_pillow():
    try:
        from PIL import Image
        return Image
    except ImportError:
        subprocess.check_call([sys.executable, "-m", "pip", "install", "--user", "pillow"])
        from PIL import Image
        return Image


def save_jpeg(im, path, kind):
    im = im.convert("RGB")
    m = max(im.size)
    if m > MAX_SIDE:
        sc = MAX_SIDE / m
        im = im.resize((max(1, int(im.size[0] * sc)), max(1, int(im.size[1] * sc))), Image.Resampling.LANCZOS)
    q = 86 if kind == "normal" else 82
    sub = 0 if kind == "normal" else 2
    im.save(path, "JPEG", quality=q, optimize=True, subsampling=sub)
    if os.path.getsize(path) > MAX_BYTES:
        im.save(path, "JPEG", quality=70, optimize=True, subsampling=sub)
    if os.path.getsize(path) > MAX_BYTES:
        raise RuntimeError(f"{path} encore trop lourd ({os.path.getsize(path)} o)")


def keep_or_recompress(src_bytes, dest, kind):
    im = Image.open(io.BytesIO(src_bytes))
    im.load()
    w, h = im.size
    if max(w, h) <= MAX_SIDE and len(src_bytes) <= 900_000 and kind != "normal":
        open(dest, "wb").write(src_bytes)
        return
    save_jpeg(im, dest, kind)


def decode_rgbe(data):
    """Décode un Radiance HDR (.hdr) en (w, h, array 'f' RGB linéaire)."""
    from array import array
    if data[:10] != b"#?RADIANCE" and data[:7] != b"#?RGBE":
        raise RuntimeError("pas un HDR Radiance")
    # Lignes ASCII depuis le début : le binaire contient parfois \r\n, on ne le cherche pas.
    i = 0
    header_lines = []
    while i < min(len(data), 8192):
        j = data.find(b"\n", i)
        if j < 0:
            raise RuntimeError("en-tête HDR tronqué")
        line_b = data[i:j]
        if line_b.endswith(b"\r"):
            line_b = line_b[:-1]
        i = j + 1
        if line_b == b"":
            break
        header_lines.append(line_b.decode("ascii", "replace"))
    header = "\n".join(header_lines)
    if "32-bit_rle_rgbe" not in header and "32-bit_rle_xyze" not in header:
        raise RuntimeError("FORMAT HDR inattendu")
    j = data.find(b"\n", i)
    if j < 0:
        raise RuntimeError("résolution HDR absente")
    line = data[i:j]
    rest = data[j + 1:]
    spec = line.decode("ascii", "replace").strip().split()
    if len(spec) != 4 or spec[0] not in ("-Y", "+Y") or spec[2] not in ("-X", "+X"):
        raise RuntimeError(f"résolution HDR inattendue: {line!r}")
    height, width = int(spec[1]), int(spec[3])
    flip_y = spec[0] == "+Y"
    buf = io.BytesIO(rest)
    rows = []
    for _ in range(height):
        rows.append(read_scanline(buf, width))
    if flip_y:
        rows.reverse()
    rgb = array("f")
    for row in rows:
        for r, g, b, e in row:
            if e == 0:
                rgb.extend((0.0, 0.0, 0.0))
            else:
                f = pow(2.0, e - 128) / 255.0
                rgb.extend((r * f, g * f, b * f))
    return width, height, rgb


def read_scanline(buf, width):
    head = buf.read(4)
    if len(head) < 4:
        raise RuntimeError("scanline HDR tronquée")
    if head[0] == 2 and head[1] == 2 and (head[2] << 8 | head[3]) == width:
        chans = []
        for _ in range(4):
            out = bytearray()
            while len(out) < width:
                n = buf.read(1)
                if not n:
                    raise RuntimeError("RLE HDR tronqué")
                count = n[0]
                if count > 128:
                    val = buf.read(1)
                    if not val:
                        raise RuntimeError("RLE HDR valeur manquante")
                    out.extend([val[0]] * (count - 128))
                elif count == 0:
                    raise RuntimeError("RLE HDR compte nul")
                else:
                    chunk = buf.read(count)
                    if len(chunk) < count:
                        raise RuntimeError("RLE HDR brut tronqué")
                    out.extend(chunk)
            chans.append(out[:width])
        return [(chans[0][i], chans[1][i], chans[2][i], chans[3][i]) for i in range(width)]
    raw = head + buf.read((width - 1) * 4)
    if len(raw) < width * 4:
        raise RuntimeError("scanline HDR non compressée trop courte")
    return [tuple(raw[i * 4:i * 4 + 4]) for i in range(width)]


def tonemap_hdr(data, dest):
    w, h, rgb = decode_rgbe(data)
    n = w * h
    step = max(1, n // 80000)
    ys = []
    for i in range(0, n, step):
        r, g, b = rgb[i * 3], rgb[i * 3 + 1], rgb[i * 3 + 2]
        ys.append(0.2126 * r + 0.7152 * g + 0.0722 * b)
    ys.sort()
    p90 = ys[min(len(ys) - 1, int(len(ys) * 0.90))]
    exposure = 0.85 / max(p90, 1e-4)
    raw = bytearray(n * 3)
    for i in range(n):
        for c in range(3):
            x = rgb[i * 3 + c] * exposure
            y = x / (1.0 + x)
            raw[i * 3 + c] = max(0, min(255, int((y ** (1.0 / 2.2)) * 255 + 0.5)))
    im = Image.frombytes("RGB", (w, h), bytes(raw))
    save_jpeg(im, dest, "albedo")


def ph_jpg(files, keys):
    for key in keys:
        block = files.get(key)
        if not block or SOURCE_RES not in block:
            continue
        entry = block[SOURCE_RES].get("jpg") or block[SOURCE_RES].get("png")
        if entry:
            return entry
    return None


def fetch_polyhaven_material(folder, aid, use):
    info = json.loads(get(f"https://api.polyhaven.com/info/{aid}"))
    files = json.loads(get(f"https://api.polyhaven.com/files/{aid}"))
    d = os.path.join(ROOT, folder)
    os.makedirs(d, exist_ok=True)
    wanted = {
        "albedo": (["Diffuse", "diff"], "albedo"),
        "normal": (["nor_gl", "Normal"], "normal"),
        "rough": (["Rough", "rough"], "rough"),
        "ao": (["AO", "ao"], "ao"),
    }
    got = []
    for name, (keys, kind) in wanted.items():
        entry = ph_jpg(files, keys)
        if not entry:
            continue
        dest = os.path.join(d, name + ".jpg")
        keep_or_recompress(get(entry["url"]), dest, kind)
        got.append(name)
    if "albedo" not in got or "normal" not in got or "rough" not in got:
        raise RuntimeError(f"maps incomplètes pour {aid}: {got}")
    authors = list(info.get("authors", {}).keys()) or ["Poly Haven"]
    return {
        "source": "Poly Haven", "id": aid, "title": info.get("name", aid),
        "authors": authors, "url": f"https://polyhaven.com/a/{aid}",
        "api": f"https://api.polyhaven.com/files/{aid}",
        "license": "CC0 1.0", "maps": sorted(got), "use": use,
        "runtime": f"JPEG {RES}, côté max {MAX_SIDE}, master {SOURCE_RES} non commité",
    }


ACG_MAPS = {
    "_Color": ("albedo", "albedo"),
    "_NormalGL": ("normal", "normal"),
    "_Roughness": ("rough", "rough"),
    "_AmbientOcclusion": ("ao", "ao"),
    "_Metalness": ("metal", "metal"),
}


def fetch_ambientcg(folder, aid, use):
    j = json.loads(get(f"https://ambientcg.com/api/v2/full_json?id={aid}&include=downloadData"))
    assets = j.get("foundAssets") or []
    if not assets:
        raise RuntimeError(f"ambientCG introuvable: {aid}")
    a = assets[0]
    attr = SOURCE_RES.upper() + "-JPG"
    downloads = a["downloadFolders"]["default"]["downloadFiletypeCategories"]["zip"]["downloads"]
    match = [x for x in downloads if x.get("attribute") == attr]
    if not match:
        raise RuntimeError(f"pas de {attr} pour {aid}")
    z = zipfile.ZipFile(io.BytesIO(get(match[0]["downloadLink"])))
    d = os.path.join(ROOT, folder)
    os.makedirs(d, exist_ok=True)
    got = []
    for n in z.namelist():
        base = os.path.basename(n)
        for suf, (name, kind) in ACG_MAPS.items():
            if base.endswith(suf + ".jpg") or base.endswith(suf + ".png"):
                keep_or_recompress(z.read(n), os.path.join(d, name + ".jpg"), kind)
                got.append(name)
    if "albedo" not in got or "normal" not in got or "rough" not in got:
        raise RuntimeError(f"maps incomplètes pour {aid}: {got}")
    return {
        "source": "ambientCG", "id": aid, "title": a.get("displayName") or aid,
        "authors": ["ambientCG (Lennart Demes)"],
        "url": f"https://ambientcg.com/a/{aid}",
        "api": f"https://ambientcg.com/api/v2/full_json?id={aid}&include=downloadData",
        "license": "CC0 1.0", "maps": sorted(set(got)), "use": use,
        "runtime": f"JPEG {RES}, côté max {MAX_SIDE}, master {SOURCE_RES} non commité",
    }


def material_complete(folder):
    d = os.path.join(ROOT, folder)
    return all(os.path.exists(os.path.join(d, n + ".jpg")) for n in ("albedo", "normal", "rough"))


def fetch_hdri(folder, aid, use, tmp):
    info = json.loads(get(f"https://api.polyhaven.com/info/{aid}"))
    files = json.loads(get(f"https://api.polyhaven.com/files/{aid}"))
    hdr = files["hdri"][SOURCE_RES]["hdr"]
    blob = get(hdr["url"])
    raw_path = os.path.join(tmp, aid + ".hdr")
    open(raw_path, "wb").write(blob)
    d = os.path.join(HDRI_ROOT, folder)
    os.makedirs(d, exist_ok=True)
    tonemap_hdr(blob, os.path.join(d, "latlong.jpg"))
    os.remove(raw_path)
    return {
        "source": "Poly Haven", "id": aid, "title": info.get("name", aid),
        "authors": list(info.get("authors", {}).keys()) or ["Poly Haven"],
        "url": f"https://polyhaven.com/a/{aid}",
        "api": f"https://api.polyhaven.com/files/{aid}",
        "license": "CC0 1.0",
        "runtime": f"JPEG équirectangulaire {RES} tonemappé (Reinhard + gamma 2.2) depuis le .hdr {SOURCE_RES} ; le .hdr n'est pas commité",
        "use": use,
    }


def write_licenses_md(index):
    path = os.path.join(ROOT, "LICENSES.md")
    with open(path, "w", encoding="utf-8") as f:
        f.write("# Textures CC0 de Pong 3D\n\n")
        f.write("Toutes les textures de ce dossier sont sous **CC0 1.0** (domaine public), sans attribution requise ; on crédite quand même.\n")
        f.write(f"Catalogue au {datetime.date.today().isoformat()}. Runtime : JPEG {RES} (albedo, normal OpenGL, roughness, AO et metal si la source les fournit).\n\n")
        f.write("| Matériau | Titre | Source | URL | Auteur(s) | Licence | Maps | Usage |\n|---|---|---|---|---|---|---|---|\n")
        for k in sorted(index):
            v = index[k]
            f.write(f"| {k} | {v['title']} | {v['source']} | {v['url']} | {', '.join(v['authors'])} | {v['license']} | {', '.join(v['maps'])} | {v['use']} |\n")
        f.write("\nHDRI d'intro : voir `assets/hdri-cc0/` et `LICENSES-CC0.md` à la racine du dépôt.\n")
        f.write("\nGlobe : assets/planete/terre-3840.jpg — NASA Visible Earth, domaine public (voir assets/planete/LICENCE.txt).\n")


def write_pack_license(pbr_index, hdri_index, facade_meta):
    path = os.path.join(REPO, "LICENSES-CC0.md")
    with open(path, "w", encoding="utf-8") as f:
        f.write("# Licences CC0 — pack PBR et HDRI d'intro\n\n")
        f.write("Les 14 assets de ce pack sont sous **CC0 1.0** (domaine public). ")
        f.write("Aucune attribution n'est exigée ; les auteurs sont cités. ")
        f.write("Aucun fichier ne provient de Textures.com, et aucune licence autre que CC0 1.0 n'est utilisée.\n\n")
        f.write("Les fichiers versionnés sont des dérivés **runtime** (JPEG, côté maximum ")
        f.write(f"{MAX_SIDE} px). Les masters 4K/8K et les `.hdr` bruts ne sont pas dans Git. ")
        f.write("Pour les télécharger puis réécrire les JPEG :\n\n")
        f.write("```bash\nSOURCE_RES=4k python3 assets/textures-cc0/fetch_pack_pbr.py\n```\n\n")
        f.write("`RES=2k` produit un runtime 2048 px. Sans variable, le script part des fichiers officiels 1K ")
        f.write("et recompresse. Les ZIP, EXR et HDR restent dans un dossier temporaire, puis sont effacés.\n\n")
        f.write("API officielles : `https://api.polyhaven.com/files/<id>` et ")
        f.write("`https://ambientcg.com/api/v2/full_json?id=<id>&include=downloadData`.\n\n")
        f.write("## Matériaux PBR\n\n")
        f.write("| Dossier | Identifiant | Titre | Source | URL | API | Auteur(s) | Licence | Maps | Usage |\n")
        f.write("|---|---|---|---|---|---|---|---|---|---|\n")
        rows = dict(pbr_index)
        rows[facade_meta["folder"]] = facade_meta
        for k in sorted(rows):
            v = rows[k]
            maps = ", ".join(v.get("maps") or [])
            f.write(f"| {k} | {v['id']} | {v['title']} | {v['source']} | {v['url']} | {v['api']} | {', '.join(v['authors'])} | {v['license']} | {maps} | {v['use']} |\n")
        f.write("\n`facade-verre` (Facade001) était déjà dans la bibliothèque. ")
        f.write("Le script ne retélécharge pas ses JPEG ; il le cite ici parce que le pack l'utilise pour le verre du portail.\n\n")
        f.write("## HDRI d'intro et réflexions d'arène\n\n")
        f.write("| Dossier | Identifiant | Titre | Source | URL | API | Auteur(s) | Licence | Runtime | Usage |\n")
        f.write("|---|---|---|---|---|---|---|---|---|---|\n")
        for k in sorted(hdri_index):
            v = hdri_index[k]
            f.write(f"| {k} | {v['id']} | {v['title']} | {v['source']} | {v['url']} | {v['api']} | {', '.join(v['authors'])} | {v['license']} | {v['runtime']} | {v['use']} |\n")
        f.write("\nLe ciel de jeu (néon, espace, plage, rétro, disco) n'est pas remplacé. ")
        f.write("L'équirectangulaire ne s'affiche qu'à l'intro, teinté par la palette du monde. ")
        f.write("En jeu il ne sert que de reflet, atténué, sur le métal et le verre. ")
        f.write("Si un JPEG manque, le rendu reprend le ciel procédural et les couleurs plates déjà en place.\n")


def ensure_materiaux_lines():
    path = os.path.join(ROOT, "materiaux.txt")
    text = open(path, encoding="utf-8").read()
    extra = []
    for folder, kind, aid, _title, use in PBR:
        token = f"{kind}:{aid}"
        if token not in text and folder not in text.split():
            extra.append(f"{folder:<20} {token:<32} {use}")
    if not extra:
        return
    with open(path, "a", encoding="utf-8") as f:
        f.write("\n# Pack PBR CC0 (sols sportifs, métal brossé, verre). HDRI : fetch_pack_pbr.py. Pas de Textures.com.\n")
        f.write("\n".join(extra) + "\n")


def write_aliases():
    path = os.path.join(ROOT, "aliases.txt")
    with open(path, "w", encoding="utf-8") as f:
        f.write("# souhait -> dossier. Lu par TextureLibrary (en plus des listes de souhaits).\n")
        for a, b in ALIASES:
            f.write(f"{a} -> {b}\n")


def main():
    global Image
    Image = need_pillow()
    ensure_materiaux_lines()
    write_aliases()
    index_path = os.path.join(ROOT, "index.json")
    index = json.load(open(index_path, encoding="utf-8")) if os.path.exists(index_path) else {}
    failures = []
    for folder, kind, aid, title, use in PBR:
        if not FORCE and material_complete(folder) and folder in index and index[folder].get("id") == aid:
            print("déjà là", folder)
            continue
        try:
            if kind == "polyhaven":
                index[folder] = fetch_polyhaven_material(folder, aid, use)
            else:
                index[folder] = fetch_ambientcg(folder, aid, use)
            if "title" not in index[folder] or not index[folder]["title"]:
                index[folder]["title"] = title
            print("ok", folder, index[folder]["maps"])
        except Exception as e:
            failures.append((folder, str(e)))
            print("ÉCHEC", folder, e, file=sys.stderr)
        json.dump(index, open(index_path, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
        open(index_path, "a", encoding="utf-8").write("\n")
    os.makedirs(HDRI_ROOT, exist_ok=True)
    hdri_path = os.path.join(HDRI_ROOT, "index.json")
    hdri_index = json.load(open(hdri_path, encoding="utf-8")) if os.path.exists(hdri_path) else {}
    tmp = tempfile.mkdtemp(prefix="pong3d-cc0-")
    try:
        for folder, aid, use in HDRI:
            dest = os.path.join(HDRI_ROOT, folder, "latlong.jpg")
            if not FORCE and os.path.exists(dest) and os.path.getsize(dest) < MAX_BYTES and hdri_index.get(folder, {}).get("id") == aid:
                print("déjà là", folder)
                continue
            try:
                hdri_index[folder] = fetch_hdri(folder, aid, use, tmp)
                print("ok", folder, os.path.getsize(dest))
            except Exception as e:
                failures.append((folder, str(e)))
                print("ÉCHEC", folder, e, file=sys.stderr)
            json.dump(hdri_index, open(hdri_path, "w", encoding="utf-8"), ensure_ascii=False, indent=1)
            open(hdri_path, "a", encoding="utf-8").write("\n")
    finally:
        shutil.rmtree(tmp, ignore_errors=True)
    facade = dict(FACADE_EXISTING)
    facade.update({
        "source": index.get("facade-verre", {}).get("source", "ambientCG"),
        "authors": index.get("facade-verre", {}).get("authors", ["ambientCG (Lennart Demes)"]),
        "title": index.get("facade-verre", {}).get("title", "Facade001"),
        "maps": index.get("facade-verre", {}).get("maps", ["albedo", "metal", "normal", "rough"]),
        "license": "CC0 1.0",
        "url": "https://ambientcg.com/a/Facade001",
        "api": "https://ambientcg.com/api/v2/full_json?id=Facade001&include=downloadData",
    })
    write_licenses_md(index)
    write_pack_license({k: index[k] for k, *_ in [(p[0],) for p in PBR] if k in index}, hdri_index, facade)
    if failures:
        print("ÉCHECS", failures, file=sys.stderr)
        return 1
    print("PACK_OK", "pbr", len(PBR), "hdri", len(hdri_index))
    return 0


if __name__ == "__main__":
    sys.exit(main())
