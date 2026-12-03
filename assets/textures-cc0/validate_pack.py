#!/usr/bin/env python3
"""Vérifie le pack CC0 intégré : présence, taille Git, licence, résolution. Sans réseau."""
import json, os, sys

ROOT = os.path.dirname(os.path.abspath(__file__))
REPO = os.path.normpath(os.path.join(ROOT, "..", ".."))
HDRI = os.path.join(REPO, "assets", "hdri-cc0")
MAX_BYTES = 1_800_000
MAX_SIDE = 1024

PBR = {
    "acier-brosse-argent": ("Metal009", True),
    "alu-brosse": ("Metal051A", True),
    "acier-brosse": ("Metal011", True),
    "verre-nuit": ("Facade011", False),
    "onyx": ("Onyx006", False),
    "parquet-gymnase": ("herringbone_parquet", False),
    "asphalte-piste": ("asphalt_track", False),
    "piste-bleue": ("running_track", False),
    "caoutchouc-gym": ("Rubber001", False),
}
HDRI_IDS = {
    "hdri-stade": "stadium_01",
    "hdri-orlando": "orlando_stadium",
    "hdri-cirque": "circus_arena",
    "hdri-lutte": "wrestling_gym",
}
REQUIRED_URLS = [
    "https://ambientcg.com/a/Metal009",
    "https://ambientcg.com/a/Metal051A",
    "https://ambientcg.com/a/Metal011",
    "https://ambientcg.com/a/Facade001",
    "https://ambientcg.com/a/Facade011",
    "https://ambientcg.com/a/Onyx006",
    "https://ambientcg.com/a/Rubber001",
    "https://polyhaven.com/a/herringbone_parquet",
    "https://polyhaven.com/a/asphalt_track",
    "https://polyhaven.com/a/running_track",
    "https://polyhaven.com/a/stadium_01",
    "https://polyhaven.com/a/orlando_stadium",
    "https://polyhaven.com/a/circus_arena",
    "https://polyhaven.com/a/wrestling_gym",
    "https://api.polyhaven.com/files/stadium_01",
    "https://ambientcg.com/api/v2/full_json?id=Metal009&include=downloadData",
]


def jpeg_size(path):
    data = open(path, "rb").read(65536)
    if data[:2] != b"\xff\xd8":
        raise RuntimeError("pas un JPEG: " + path)
    i = 2
    while i + 8 < len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        marker = data[i + 1]
        if marker in (0xC0, 0xC1, 0xC2):
            h = int.from_bytes(data[i + 5:i + 7], "big")
            w = int.from_bytes(data[i + 7:i + 9], "big")
            return w, h
        if marker == 0xD8 or marker == 0xD9 or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        seglen = int.from_bytes(data[i + 2:i + 4], "big")
        i += 2 + seglen
    # SOF plus loin que 64 Ko : relire le fichier.
    data = open(path, "rb").read()
    i = 2
    while i + 8 < len(data):
        if data[i] != 0xFF:
            i += 1
            continue
        marker = data[i + 1]
        if marker in (0xC0, 0xC1, 0xC2):
            h = int.from_bytes(data[i + 5:i + 7], "big")
            w = int.from_bytes(data[i + 7:i + 9], "big")
            return w, h
        if marker == 0xD8 or marker == 0xD9 or 0xD0 <= marker <= 0xD7:
            i += 2
            continue
        seglen = int.from_bytes(data[i + 2:i + 4], "big")
        i += 2 + seglen
    raise RuntimeError("SOF introuvable: " + path)


def main():
    errors = []
    index = json.load(open(os.path.join(ROOT, "index.json"), encoding="utf-8"))
    for folder, (aid, want_metal) in PBR.items():
        meta = index.get(folder)
        if not meta or meta.get("id") != aid or meta.get("license") != "CC0 1.0":
            errors.append(f"index {folder} != {aid} CC0")
        for name in ("albedo", "normal", "rough"):
            p = os.path.join(ROOT, folder, name + ".jpg")
            if not os.path.exists(p):
                errors.append("manque " + p)
                continue
            sz = os.path.getsize(p)
            if sz > MAX_BYTES or sz < 1000:
                errors.append(f"taille {p} {sz}")
            w, h = jpeg_size(p)
            if max(w, h) > MAX_SIDE or min(w, h) < 8:
                errors.append(f"résolution {p} {w}x{h}")
        if want_metal:
            mp = os.path.join(ROOT, folder, "metal.jpg")
            if not os.path.exists(mp):
                errors.append("metal manquant " + folder)
            elif "metal" not in (meta or {}).get("maps", []):
                errors.append("index sans metal " + folder)
    if index.get("facade-verre", {}).get("id") != "Facade001":
        errors.append("Facade001 / facade-verre absent")
    hdri_index = json.load(open(os.path.join(HDRI, "index.json"), encoding="utf-8"))
    for folder, aid in HDRI_IDS.items():
        meta = hdri_index.get(folder)
        if not meta or meta.get("id") != aid or meta.get("license") != "CC0 1.0":
            errors.append(f"hdri index {folder}")
        p = os.path.join(HDRI, folder, "latlong.jpg")
        if not os.path.exists(p):
            errors.append("manque " + p)
            continue
        sz = os.path.getsize(p)
        w, h = jpeg_size(p)
        if sz > MAX_BYTES or max(w, h) > MAX_SIDE or w < h:
            errors.append(f"hdri {folder} {w}x{h} {sz}")
    lic = open(os.path.join(REPO, "LICENSES-CC0.md"), encoding="utf-8").read()
    if lic.count("CC0 1.0") < 3:
        errors.append("LICENSES-CC0.md sans CC0")
    for u in REQUIRED_URLS:
        if u not in lic:
            errors.append("licence sans " + u)
    for aid in list(PBR.values()) + [("Facade001", False)] + [(v, False) for v in HDRI_IDS.values()]:
        if aid[0] not in lic:
            errors.append("licence sans id " + aid[0])
    banned = []
    for dp, _, fns in os.walk(os.path.join(REPO, "assets", "hdri-cc0")):
        for fn in fns:
            if fn.lower().endswith((".hdr", ".exr", ".zip")):
                banned.append(os.path.join(dp, fn))
    for dp, _, fns in os.walk(ROOT):
        for fn in fns:
            if fn.lower().endswith((".hdr", ".exr", ".zip")):
                banned.append(os.path.join(dp, fn))
    if banned:
        errors.append("bruts versionnés: " + ", ".join(banned))
    aliases = open(os.path.join(ROOT, "aliases.txt"), encoding="utf-8").read()
    for aid, folder in [("Metal009", "acier-brosse-argent"), ("stadium_01", "hdri-stade"), ("Facade001", "facade-verre")]:
        if f"{aid} -> {folder}" not in aliases:
            errors.append(f"alias {aid}")
    if errors:
        print("\n".join(errors))
        return 1
    print("PACK_VALIDE", len(PBR), "pbr +", len(HDRI_IDS), "hdri + Facade001")
    return 0


if __name__ == "__main__":
    sys.exit(main())
