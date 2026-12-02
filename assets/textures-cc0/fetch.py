#!/usr/bin/env python3
"""Télécharge les matériaux CC0 listés dans materiaux.txt (+ listes de souhaits des sections).
Poly Haven (API v1, 1k JPG) et ambientCG (API v2, zip 1K-JPG). Écrit LICENSES.md et index.json."""
import json, os, sys, shutil, urllib.request, zipfile, io, datetime
ROOT = os.path.dirname(os.path.abspath(__file__))
UA = {"User-Agent": "Pong3D-textures/1.0 (dev local)"}
RES = os.environ.get("RES", "1k")
import subprocess
def get(url):
    # curl (certificats système) : l'urllib de ce Python n'a pas de magasin de certificats
    return subprocess.run(["curl", "-sSfL", "--retry", "2", "-A", UA["User-Agent"], url], check=True, capture_output=True, timeout=180).stdout
def stat():
    s = os.statvfs(ROOT); return s.f_bavail * s.f_frsize
def lines(path):
    if not os.path.exists(path): return []
    out = []
    for l in open(path, encoding="utf-8"):
        l = l.split("#")[0].strip()
        if not l: continue
        p = l.split(None, 2)
        if len(p) >= 2 and ":" in p[1]: out.append((p[0], p[1], p[2] if len(p) > 2 else ""))
    return out
mats = lines(os.path.join(ROOT, "materiaux.txt"))
for w in ["../../contrib/alpha-1.0/A3-arenes-tables-x2/textures-wishlist.txt", "../../contrib/sections-20261130/06-phare/textures-wishlist.txt",
          "../../contrib/alpha-1.0/06-phare/textures-wishlist.txt",
          "../../contrib/alpha-1.0/A2-ville-aretes/textures-wishlist.txt", "../../contrib/alpha-1.0/A1-histoires/textures-wishlist.txt"]:
    p = os.path.normpath(os.path.join(ROOT, w))
    extra = lines(p)
    if extra: print("liste de souhaits :", p, len(extra)); mats += [m for m in extra if m[0] not in {x[0] for x in mats}]
index = json.load(open(os.path.join(ROOT, "index.json"))) if os.path.exists(os.path.join(ROOT, "index.json")) else {}
for name, src, use in mats:
    if stat() < 20 * 1024**3: print("ARRÊT : moins de 20 Go libres"); break
    d = os.path.join(ROOT, name)
    if name in index and os.path.exists(os.path.join(d, "albedo.jpg")): continue
    os.makedirs(d, exist_ok=True)
    kind, aid = src.split(":", 1)
    try:
        if kind == "polyhaven":
            info = json.loads(get(f"https://api.polyhaven.com/info/{aid}"))
            files = json.loads(get(f"https://api.polyhaven.com/files/{aid}"))
            maps = {"albedo": ["Diffuse", "diff"], "normal": ["nor_gl", "Normal"], "rough": ["Rough", "rough"], "ao": ["AO", "ao"]}
            got = {}
            for k, keys in maps.items():
                for key in keys:
                    m = files.get(key)
                    if m and RES in m and "jpg" in m[RES]:
                        open(os.path.join(d, k + ".jpg"), "wb").write(get(m[RES]["jpg"]["url"])); got[k] = m[RES]["jpg"]["url"]; break
            index[name] = {"source": "Poly Haven", "id": aid, "title": info.get("name", aid), "authors": list(info.get("authors", {}).keys()),
                           "url": f"https://polyhaven.com/a/{aid}", "license": "CC0 1.0", "maps": sorted(got), "use": use}
        elif kind == "ambientcg":
            j = json.loads(get(f"https://ambientcg.com/api/v2/full_json?id={aid}&include=downloadData"))
            a = j["foundAssets"][0]
            dl = [x for x in a["downloadFolders"]["default"]["downloadFiletypeCategories"]["zip"]["downloads"] if x["attribute"] == RES.upper() + "-JPG"][0]
            z = zipfile.ZipFile(io.BytesIO(get(dl["downloadLink"])))
            got = []
            ren = {"_Color": "albedo", "_NormalGL": "normal", "_Roughness": "rough", "_AmbientOcclusion": "ao", "_Opacity": "opacity", "_Metalness": "metal"}
            for n in z.namelist():
                for suf, k in ren.items():
                    if n.endswith(suf + ".jpg"):
                        open(os.path.join(d, k + ".jpg"), "wb").write(z.read(n)); got.append(k)
            index[name] = {"source": "ambientCG", "id": aid, "title": aid, "authors": ["ambientCG (Lennart Demes)"],
                           "url": f"https://ambientcg.com/view?id={aid}", "license": "CC0 1.0", "maps": sorted(got), "use": use}
        print("ok", name, index[name]["maps"])
    except Exception as e:
        print("ÉCHEC", name, src, e)
    json.dump(index, open(os.path.join(ROOT, "index.json"), "w"), ensure_ascii=False, indent=1)
# LICENSES.md
with open(os.path.join(ROOT, "LICENSES.md"), "w", encoding="utf-8") as f:
    f.write("# Textures CC0 de Pong 3D\n\nToutes les textures de ce dossier sont sous **CC0 1.0** (domaine public), sans attribution requise ; on crédite quand même.\n")
    f.write(f"Téléchargées le {datetime.date.today().isoformat()} en {RES} JPG (albedo, normal OpenGL, roughness, AO si disponible).\n\n")
    f.write("| Matériau | Titre | Source | URL | Auteur(s) | Licence | Maps | Usage |\n|---|---|---|---|---|---|---|---|\n")
    for k in sorted(index):
        v = index[k]
        f.write(f"| {k} | {v['title']} | {v['source']} | {v['url']} | {', '.join(v['authors'])} | {v['license']} | {', '.join(v['maps'])} | {v['use']} |\n")
    f.write("\nGlobe : assets/planete/terre-3840.jpg — NASA Visible Earth, domaine public (voir assets/planete/LICENCE.txt).\n")
tot = sum(os.path.getsize(os.path.join(dp, fn)) for dp, _, fns in os.walk(ROOT) for fn in fns)
print("TOTAL_MO", round(tot / 1e6, 1), "MATERIAUX", len(index))
