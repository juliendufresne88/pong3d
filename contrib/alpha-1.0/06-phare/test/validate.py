#!/usr/bin/env python3
# -*- coding: utf-8 -*-
import re, sys, pathlib
root = pathlib.Path(__file__).resolve().parents[1]
text = (root / "textures-wishlist.txt").read_text(encoding="utf-8")
aliases = []
for raw in text.splitlines():
    line = raw.split("#", 1)[0].strip()
    if not line:
        continue
    m = re.match(r"^(\S+)\s+->\s+(\S+)\s*$", line)
    if not m:
        print("ligne invalide:", raw)
        sys.exit(1)
    aliases.append(m.groups())
need = ["phare_pierre","phare_bande","phare_lanterne","phare_metal","phare_toit","phare_porte"]
have = [a for a,_ in aliases]
missing = [n for n in need if n not in have]
if missing:
    print("matériaux manquants:", missing)
    sys.exit(1)
# SectionPhare / PhareTextures must not call TextureLibrary as code
for fn in ("SectionPhare.swift", "PhareTextures.swift"):
    src = (root / fn).read_text(encoding="utf-8")
    # strip comments and strings roughly: fail if a call appears
    if re.search(r'(?<![/\w])TextureLibrary\s*\.', src):
        # allow mentions in comments (// or /* */)
        code = re.sub(r'//.*?$', '', src, flags=re.M)
        code = re.sub(r'/\*.*?\*/', '', code, flags=re.S)
        if re.search(r'TextureLibrary\s*\.', code):
            print(f"{fn} cite TextureLibrary dans le code (interdit)")
            sys.exit(1)
hook = (root / "PhareTextureHook.swift").read_text(encoding="utf-8")
if "TextureLibrary.material" not in hook:
    print("hook sans TextureLibrary.material")
    sys.exit(1)
print(f"OK  wishlist {len(aliases)} aliases, {len(need)} matériaux requis, garde TextureLibrary respectée")
