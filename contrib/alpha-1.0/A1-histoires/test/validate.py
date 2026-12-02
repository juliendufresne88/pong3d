#!/usr/bin/env python3
# -*- coding: utf-8 -*-
import json, sys, pathlib, collections

ROOT = pathlib.Path(__file__).resolve().parents[1]
NOCS = [
"ALG","ARG","AUS","AUT","BLR","BEL","BIH","BRA","BUL","CMR","CAN","QUE","CHI","CHN","TPE",
"COL","CGO","COD","CRO","CUB","CZE","TCH","DEN","DJI","DOM","ECU","EGY","EST","FIJ","FIN",
"FRA","GER","GHA","GBR","GRE","GUY","HON","HKG","HUN","IND","INA","IRI","IRQ","ISR","ITA",
"JAM","JPN","JOR","KAZ","KUW","LAT","LBN","LBA","LTU","LUX","MAD","MAS","MDV","MRI","MEX",
"MDA","MON","MGL","MAR","NEP","NED","NZL","NGR","PRK","PAK","PAR","PER","PHI","POL","POR",
"PUR","QAT","ROU","RUS","KSA","SEN","SRB","SCG","SGP","SVK","SLO","RSA","KOR","URS","ESP",
"SUD","SWE","SUI","SYR","THA","TOG","TTO","TUN","TUR","TKM","UGA","UKR","USA","UZB","VAN",
"VEN","VIE","FRG","YUG",
]
SIT = ["avant-match","balle-de-match","remontee","defaite","victoire","coupe","planete"]

def main():
    p = ROOT / "stories.json"
    data = json.loads(p.read_text(encoding="utf-8"))
    err = []
    pays = data.get("pays") or {}
    if set(pays) != set(NOCS):
        err.append(f"pays : manquants={sorted(set(NOCS)-set(pays))} extra={sorted(set(pays)-set(NOCS))}")
    for c in NOCS:
        a = pays.get(c) or []
        if not (2 <= len(a) <= 4):
            err.append(f"pays {c}: {len(a)} textes")
        for i,s in enumerate(a):
            if not isinstance(s,str) or len(s.strip()) < 40:
                err.append(f"pays {c}[{i}] trop court")
    ar = data.get("arene") or {}
    if set(ar) != {str(i) for i in range(27)}:
        err.append("arene: clés incorrectes")
    for i in range(27):
        a = ar.get(str(i)) or []
        if not (2 <= len(a) <= 4):
            err.append(f"arene {i}: {len(a)}")
        for j,s in enumerate(a):
            if not isinstance(s,str) or len(s.strip()) < 40:
                err.append(f"arene {i}[{j}] trop court")
    jo = data.get("joueur") or {}
    for i in range(30):
        for k in (str(i), f"{i}-bio", f"{i}-manie", f"{i}-citation"):
            a = jo.get(k) or []
            if not a:
                err.append(f"joueur manque {k}")
            for s in a:
                if not isinstance(s,str) or len(s.strip()) < 20:
                    err.append(f"joueur {k} trop court")
    sit = data.get("situation") or {}
    if set(sit) != set(SIT):
        err.append(f"situation clés: {sorted(sit)}")
    for k in SIT:
        if len(sit.get(k) or []) < 5:
            err.append(f"situation {k}: {len(sit.get(k) or [])}")
    news = (data.get("news") or {}).get("*") or []
    if len(news) < 8:
        err.append(f"news: {len(news)}")
    # doublons globaux
    bag = []
    def walk(o):
        if isinstance(o, list):
            for x in o:
                if isinstance(x, str): bag.append(x)
                else: walk(x)
        elif isinstance(o, dict):
            for k,v in o.items():
                if not str(k).startswith("_"): walk(v)
    walk({k:v for k,v in data.items() if not str(k).startswith("_")})
    dups = [t for t,n in collections.Counter(bag).items() if n>1]
    if dups:
        err.append(f"doublons: {len(dups)} (ex. {dups[0][:60]})")
    if err:
        print("ÉCHEC")
        for e in err[:30]:
            print(" -", e)
        sys.exit(1)
    print(f"OK  {p.name}  {len(NOCS)} pays, 27 arènes, 30 joueurs, {len(SIT)} situations, {len(news)} news, {len(bag)} textes")

if __name__ == "__main__":
    main()
