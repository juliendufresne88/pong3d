#!/usr/bin/env python3
"""Construit l'atlas des 109 drapeaux.

Source : fichiers SVG officiels de Wikimedia Commons (construction géométrique
publiée, couleurs sRGB du fichier). Chaque drapeau est rasterisé à 4× puis
réduit par moyenne de boîte (anti-crénelage). L'ordre est celui de core/src/noc.c.

Écrit core/src/flags_atlas.c et les planches Avant/Après sous /opt/cursor/artifacts/flags
quand ce dossier existe, sinon sous /tmp/flagbuild/out.
"""
from __future__ import annotations

import os
import re
import subprocess
import sys
import time
import urllib.error
import urllib.parse
import urllib.request
from collections import OrderedDict
from concurrent.futures import ThreadPoolExecutor, as_completed
from io import BytesIO
from pathlib import Path

from PIL import Image, ImageDraw, ImageFont

ROOT = Path(__file__).resolve().parents[1]
NOC = ROOT / "core" / "src" / "noc.c"
OUT_C = ROOT / "core" / "src" / "flags_atlas.c"
CACHE = Path("/tmp/flagbuild/svg")
ART = Path("/opt/cursor/artifacts/flags")
UA = "Pong3DFlagAtlas/1.0 (local geometric flag atlas; raster supersample)"
LONG = 384
PAD = 2
MAX_W = 4096

# Nom de fichier Commons, dans l'ordre d'essai. Les entrées historiques suivent
# le drapeau alors en usage (ou, pour FRG, le même drapeau civil que l'Allemagne).
FILES = {
    "ALG": ["Flag_of_Algeria.svg"],
    "ARG": ["Flag_of_Argentina.svg"],
    "AUS": ["Flag_of_Australia.svg"],
    "AUT": ["Flag_of_Austria.svg"],
    "BLR": ["Flag_of_Belarus.svg"],
    "BEL": ["Flag_of_Belgium.svg"],
    "BIH": ["Flag_of_Bosnia_and_Herzegovina.svg"],
    "BRA": ["Flag_of_Brazil.svg"],
    "BUL": ["Flag_of_Bulgaria.svg"],
    "CMR": ["Flag_of_Cameroon.svg"],
    "CAN": ["Flag_of_Canada.svg"],
    "QUE": ["Flag_of_Quebec.svg"],
    "CHI": ["Flag_of_Chile.svg"],
    "CHN": ["Flag_of_the_People's_Republic_of_China.svg", "Flag_of_China.svg"],
    "TPE": ["Flag_of_Chinese_Taipei_for_Olympic_Games.svg"],
    "COL": ["Flag_of_Colombia.svg"],
    "CGO": ["Flag_of_the_Republic_of_the_Congo.svg"],
    "COD": ["Flag_of_the_Democratic_Republic_of_the_Congo.svg"],
    "CRO": ["Flag_of_Croatia.svg"],
    "CUB": ["Flag_of_Cuba.svg"],
    "CZE": ["Flag_of_the_Czech_Republic.svg"],
    "TCH": ["Flag_of_Czechoslovakia.svg"],
    "DEN": ["Flag_of_Denmark.svg"],
    "DJI": ["Flag_of_Djibouti.svg"],
    "DOM": ["Flag_of_the_Dominican_Republic.svg"],
    "ECU": ["Flag_of_Ecuador.svg"],
    "EGY": ["Flag_of_Egypt.svg"],
    "EST": ["Flag_of_Estonia.svg"],
    "FIJ": ["Flag_of_Fiji.svg"],
    "FIN": ["Flag_of_Finland.svg"],
    "FRA": ["Flag_of_France.svg"],
    "GER": ["Flag_of_Germany.svg"],
    "GHA": ["Flag_of_Ghana.svg"],
    "GBR": ["Flag_of_the_United_Kingdom.svg"],
    "GRE": ["Flag_of_Greece.svg"],
    "GUY": ["Flag_of_Guyana.svg"],
    "HON": ["Flag_of_Honduras.svg"],
    "HKG": ["Flag_of_Hong_Kong.svg"],
    "HUN": ["Flag_of_Hungary.svg"],
    "IND": ["Flag_of_India.svg"],
    "INA": ["Flag_of_Indonesia.svg"],
    "IRI": ["Flag_of_Iran.svg"],
    "IRQ": ["Flag_of_Iraq.svg"],
    "ISR": ["Flag_of_Israel.svg"],
    "ITA": ["Flag_of_Italy.svg"],
    "JAM": ["Flag_of_Jamaica.svg"],
    "JPN": ["Flag_of_Japan.svg"],
    "JOR": ["Flag_of_Jordan.svg"],
    "KAZ": ["Flag_of_Kazakhstan.svg"],
    "KUW": ["Flag_of_Kuwait.svg"],
    "LAT": ["Flag_of_Latvia.svg"],
    "LBN": ["Flag_of_Lebanon.svg"],
    "LBA": ["Flag_of_Libya.svg"],
    "LTU": ["Flag_of_Lithuania.svg"],
    "LUX": ["Flag_of_Luxembourg.svg"],
    "MAD": ["Flag_of_Madagascar.svg"],
    "MAS": ["Flag_of_Malaysia.svg"],
    "MDV": ["Flag_of_the_Maldives.svg"],
    "MRI": ["Flag_of_Mauritius.svg"],
    "MEX": ["Flag_of_Mexico.svg"],
    "MDA": ["Flag_of_Moldova.svg"],
    "MON": ["Flag_of_Monaco.svg"],
    "MGL": ["Flag_of_Mongolia.svg"],
    "MAR": ["Flag_of_Morocco.svg"],
    "NEP": ["Flag_of_Nepal.svg"],
    "NED": ["Flag_of_the_Netherlands.svg"],
    "NZL": ["Flag_of_New_Zealand.svg"],
    "NGR": ["Flag_of_Nigeria.svg"],
    "PRK": ["Flag_of_North_Korea.svg"],
    "PAK": ["Flag_of_Pakistan.svg"],
    "PAR": ["Flag_of_Paraguay.svg"],
    "PER": ["Flag_of_Peru.svg"],
    "PHI": ["Flag_of_the_Philippines.svg"],
    "POL": ["Flag_of_Poland.svg"],
    "POR": ["Flag_of_Portugal.svg"],
    "PUR": ["Flag_of_Puerto_Rico.svg"],
    "QAT": ["Flag_of_Qatar.svg"],
    "ROU": ["Flag_of_Romania.svg"],
    "RUS": ["Flag_of_Russia.svg"],
    "KSA": ["Flag_of_Saudi_Arabia.svg"],
    "SEN": ["Flag_of_Senegal.svg"],
    "SRB": ["Flag_of_Serbia.svg"],
    "SCG": ["Flag_of_Serbia_and_Montenegro.svg"],
    "SGP": ["Flag_of_Singapore.svg"],
    "SVK": ["Flag_of_Slovakia.svg"],
    "SLO": ["Flag_of_Slovenia.svg"],
    "RSA": ["Flag_of_South_Africa.svg"],
    "KOR": ["Flag_of_South_Korea.svg"],
    "URS": ["Flag_of_the_Soviet_Union.svg"],
    "ESP": ["Flag_of_Spain.svg"],
    "SUD": ["Flag_of_Sudan.svg"],
    "SWE": ["Flag_of_Sweden.svg"],
    "SUI": ["Flag_of_Switzerland.svg"],
    "SYR": ["Flag_of_Syria.svg"],
    "THA": ["Flag_of_Thailand.svg"],
    "TOG": ["Flag_of_Togo.svg"],
    "TTO": ["Flag_of_Trinidad_and_Tobago.svg"],
    "TUN": ["Flag_of_Tunisia.svg"],
    "TUR": ["Flag_of_Turkey.svg"],
    "TKM": ["Flag_of_Turkmenistan.svg"],
    "UGA": ["Flag_of_Uganda.svg"],
    "UKR": ["Flag_of_Ukraine.svg"],
    "USA": ["Flag_of_the_United_States.svg"],
    "UZB": ["Flag_of_Uzbekistan.svg"],
    "VAN": ["Flag_of_Vanuatu.svg"],
    "VEN": ["Flag_of_Venezuela.svg"],
    "VIE": ["Flag_of_Vietnam.svg"],
    "FRG": ["Flag_of_Germany.svg"],
    "YUG": ["Flag_of_Yugoslavia_(1946–1992).svg", "Flag_of_SFR_Yugoslavia.svg"],
    "KEN": ["Flag_of_Kenya.svg"],
}


def noc_rows():
    text = NOC.read_text(encoding="utf-8")
    rows = re.findall(r'\{"([A-Z]{3})", "([^"]+)", (\d+), \{([^}]+)\}\}', text)
    if len(rows) != 109:
        raise SystemExit(f"noc.c : {len(rows)} entrées, 109 attendues")
    out = []
    for code, name, n, cols in rows:
        parts = [c.strip() for c in cols.split(",")]
        rgb = []
        for p in parts[: int(n)]:
            h = int(p, 16)
            rgb.append(((h >> 16) & 255, (h >> 8) & 255, h & 255))
        out.append((code, name, rgb))
    missing = [c for c, _, _ in out if c not in FILES]
    if missing:
        raise SystemExit("fichiers SVG non mappés : " + " ".join(missing))
    return out


def download(code: str) -> Path:
    CACHE.mkdir(parents=True, exist_ok=True)
    dest = CACHE / f"{code}.svg"
    if dest.exists() and dest.stat().st_size > 80:
        head = dest.read_bytes()[:80].lstrip()
        if head.startswith(b"<") and not head.lower().startswith(b"<html") and not head.lower().startswith(b"<!doctype"):
            return dest
    time.sleep(0.85)
    last = "aucun essai"
    for name in FILES[code]:
        url = "https://commons.wikimedia.org/wiki/Special:FilePath/" + urllib.parse.quote(name, safe="()")
        for attempt in range(6):
            try:
                req = urllib.request.Request(url, headers={"User-Agent": UA})
                with urllib.request.urlopen(req, timeout=40) as resp:
                    data = resp.read()
                break
            except urllib.error.HTTPError as e:
                last = f"{name}: HTTP {e.code}"
                if e.code == 429 and attempt < 5:
                    time.sleep(3.0 * (attempt + 1))
                    continue
                data = b""
                break
            except Exception as e:
                last = f"{name}: {e}"
                data = b""
                break
        else:
            data = b""
        head = data[:80].lstrip().lower()
        if len(data) < 80 or head.startswith(b"<html") or head.startswith(b"<!doctype") or b"<svg" not in data[:500].lower():
            last = f"{name}: réponse non SVG ({len(data)} o)"
            continue
        dest.write_bytes(data)
        print(f"  {code} <- {name} ({len(data)} o)")
        return dest
    raise SystemExit(f"échec téléchargement {code} : {last}")


def svg_aspect(path: Path) -> float:
    text = path.read_text(encoding="utf-8", errors="replace")[:8000]
    # width/height sont la proportion affichée. Le viewBox peut être un
    # quadrillage étiré (Qatar : viewBox 75×18, drapeau 1400×550).
    wm = re.search(r'\bwidth\s*=\s*"([0-9.]+)', text)
    hm = re.search(r'\bheight\s*=\s*"([0-9.]+)', text)
    if wm and hm:
        w, h = float(wm.group(1)), float(hm.group(1))
        if w > 0 and h > 0:
            return w / h
    m = re.search(r'viewBox\s*=\s*"([^"]+)"', text)
    if m:
        parts = m.group(1).replace(",", " ").split()
        if len(parts) == 4:
            w, h = float(parts[2]), float(parts[3])
            if w > 0 and h > 0:
                return w / h
    raise SystemExit(f"aspect introuvable : {path}")


def target_size(aspect: float) -> tuple[int, int]:
    if aspect >= 1:
        tw = LONG
        th = max(1, round(LONG / aspect))
    else:
        th = LONG
        tw = max(1, round(LONG * aspect))
    return tw, th


def bleed(im: Image.Image) -> Image.Image:
    """Propage la couleur des pixels opaques dans le transparent voisin (évite le liseré noir)."""
    if im.getextrema()[3][0] > 16:
        return im
    px = im.load()
    w, h = im.size
    im = im.copy()
    px = im.load()
    for _ in range(3):
        src = im.copy().load()
        for y in range(h):
            for x in range(w):
                if src[x, y][3] > 16:
                    continue
                for dx, dy in ((1, 0), (-1, 0), (0, 1), (0, -1)):
                    nx, ny = x + dx, y + dy
                    if 0 <= nx < w and 0 <= ny < h and src[nx, ny][3] > 16:
                        r, g, b, _a = src[nx, ny]
                        px[x, y] = (r, g, b, 0)
                        break
    return im


def render(code: str, path: Path) -> Image.Image:
    aspect = svg_aspect(path)
    tw, th = target_size(aspect)
    raw = path.with_suffix(".4x.png")
    proc = subprocess.run(
        ["rsvg-convert", "-w", str(tw * 4), "-h", str(th * 4), "--unlimited", "-o", str(raw), str(path)],
        capture_output=True, text=True, timeout=90,
    )
    if proc.returncode != 0:
        raise SystemExit(f"rsvg {code}: {proc.stderr[-400:]}")
    im = Image.open(raw).convert("RGBA")
    im = im.resize((tw, th), Image.Resampling.BOX)
    im = bleed(im)
    opaque = sum(1 for p in im.getdata() if p[3] > 200)
    ratio = opaque / (tw * th)
    if ratio < 0.40:
        raise SystemExit(f"{code} trop transparent ({ratio:.2f})")
    # Au moins deux couleurs opaques.
    colors = set()
    step_x = max(1, tw // 24)
    step_y = max(1, th // 24)
    pix = im.load()
    for y in range(0, th, step_y):
        for x in range(0, tw, step_x):
            r, g, b, a = pix[x, y]
            if a > 200:
                colors.add((r // 24, g // 24, b // 24))
    if len(colors) < 2:
        raise SystemExit(f"{code} drapeau plat ({len(colors)} couleur)")
    print(f"  {code} {tw}x{th} aspect {aspect:.4f} opaque {ratio:.2f}")
    return im


def extrude(atlas: Image.Image, im: Image.Image, x: int, y: int) -> None:
    w, h = im.size
    atlas.paste(im, (x + PAD, y + PAD), im)
    left = im.crop((0, 0, 1, h))
    right = im.crop((w - 1, 0, w, h))
    top = im.crop((0, 0, w, 1))
    bot = im.crop((0, h - 1, w, h))
    for i in range(PAD):
        atlas.paste(left, (x + i, y + PAD))
        atlas.paste(right, (x + PAD + w + i, y + PAD))
        atlas.paste(top, (x + PAD, y + i))
        atlas.paste(bot, (x + PAD, y + PAD + h + i))
    corner = im.getpixel((0, 0))
    corner_r = im.getpixel((w - 1, 0))
    corner_b = im.getpixel((0, h - 1))
    corner_br = im.getpixel((w - 1, h - 1))
    draw = ImageDraw.Draw(atlas)
    draw.rectangle([x, y, x + PAD - 1, y + PAD - 1], fill=corner)
    draw.rectangle([x + PAD + w, y, x + PAD + w + PAD - 1, y + PAD - 1], fill=corner_r)
    draw.rectangle([x, y + PAD + h, x + PAD - 1, y + PAD + h + PAD - 1], fill=corner_b)
    draw.rectangle([x + PAD + w, y + PAD + h, x + PAD + w + PAD - 1, y + PAD + h + PAD - 1], fill=corner_br)


def pack(images: list[Image.Image]):
    x = y = row_h = 0
    max_x = 0
    places = []
    for im in images:
        pw, ph = im.size[0] + PAD * 2, im.size[1] + PAD * 2
        if x > 0 and x + pw > MAX_W:
            y += row_h
            x = 0
            row_h = 0
        places.append((x, y))
        x += pw
        row_h = max(row_h, ph)
        max_x = max(max_x, x)
    atlas_w = (max_x + 63) // 64 * 64
    atlas_h = (y + row_h + 3) // 4 * 4
    atlas = Image.new("RGBA", (atlas_w, atlas_h), (0, 0, 0, 0))
    rects = []
    for im, (px, py) in zip(images, places):
        extrude(atlas, im, px, py)
        rects.append((px + PAD, py + PAD, im.size[0], im.size[1]))
    return atlas, rects


def write_c(png: bytes, rects, aspects):
    lines = [
        "/* Généré par tools/build_flag_atlas.py. Ne pas éditer à la main.",
        " * PNG RGBA8, drapeaux dans l'ordre de noc.c, proportions conservées. */",
        "#include <stdint.h>",
        "typedef struct { uint16_t x, y, w, h; float aspect; } PgFlagGeom;",
        "const unsigned char pg_flag_png[] = {",
    ]
    for i in range(0, len(png), 16):
        chunk = png[i : i + 16]
        lines.append("    " + ",".join(f"0x{b:02x}" for b in chunk) + ",")
    lines.append("};")
    lines.append(f"const unsigned int pg_flag_png_len = {len(png)};")
    lines.append("const PgFlagGeom pg_flag_geom[] = {")
    for (x, y, w, h), aspect in zip(rects, aspects):
        lines.append(f"    {{{x}, {y}, {w}, {h}, {aspect:.8f}f}},")
    lines.append("};")
    lines.append(f"const int pg_flag_geom_count = {len(rects)};")
    lines.append("")
    OUT_C.write_text("\n".join(lines), encoding="utf-8")
    print(f"écrit {OUT_C} ({OUT_C.stat().st_size} o, png {len(png)} o)")


def font(size: int):
    for p in (
        "/usr/share/fonts/truetype/dejavu/DejaVuSans-Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSans.ttf",
    ):
        if os.path.exists(p):
            return ImageFont.truetype(p, size)
    return ImageFont.load_default()


def stripe(cols, w, h) -> Image.Image:
    im = Image.new("RGB", (w, h))
    dr = ImageDraw.Draw(im)
    n = max(len(cols), 1)
    for i, c in enumerate(cols):
        x0 = int(round(i * w / n))
        x1 = int(round((i + 1) * w / n))
        dr.rectangle([x0, 0, max(x0, x1 - 1), h - 1], fill=c)
    return im


def fit(im: Image.Image, w: int, h: int) -> Image.Image:
    canvas = Image.new("RGBA", (w, h), (24, 24, 28, 255))
    scale = min(w / im.size[0], h / im.size[1])
    nw, nh = max(1, int(im.size[0] * scale)), max(1, int(im.size[1] * scale))
    r = im.resize((nw, nh), Image.Resampling.BOX)
    canvas.paste(r, ((w - nw) // 2, (h - nh) // 2), r)
    return canvas


def sheets(rows, images, kenya):
    ART.mkdir(parents=True, exist_ok=True)
    f_title = font(22)
    f_small = font(16)
    by_code = {rows[i][0]: images[i] for i in range(len(rows))}

    def compare_row(code, name, before, after, note):
        bw, bh = 520, 300
        canvas = Image.new("RGB", (bw * 2 + 48, bh + 78), (16, 16, 20))
        dr = ImageDraw.Draw(canvas)
        dr.text((12, 8), f"{name}  ·  {code}", fill=(240, 240, 240), font=f_title)
        dr.text((12, 40), "AVANT  —  bandes des 2 ou 3 couleurs", fill=(190, 190, 190), font=f_small)
        dr.text((bw + 36, 40), "APRÈS  —  drapeau officiel, proportions conservées", fill=(190, 220, 190), font=f_small)
        canvas.paste(before.convert("RGB"), (12, 66))
        canvas.paste(after.convert("RGB"), (bw + 36, 66))
        if note:
            dr.text((12, bh + 70 - 8), note, fill=(220, 190, 120), font=f_small)
        return canvas

    featured = []
    for code in ("CAN", "JPN", "BRA", "SUI"):
        name = next(n for c, n, _cols in rows if c == code)
        cols = next(cols for c, _n, cols in rows if c == code)
        before = stripe(cols, 520, 300)
        after = fit(by_code[code], 520, 300)
        im = compare_row(code, name, before, after, "")
        im.save(ART / f"avant-apres-{code}.png")
        featured.append(im)
    ken_before = Image.new("RGB", (520, 300), (36, 36, 42))
    kd = ImageDraw.Draw(ken_before)
    kd.rectangle([6, 6, 513, 293], outline=(180, 70, 70), width=3)
    kd.text((24, 120), "Aucun code KEN dans les 109 nations", fill=(230, 230, 230), font=f_small)
    ken_after = fit(kenya, 520, 300)
    ken = compare_row(
        "KEN",
        "Kenya (hors effectif)",
        ken_before,
        ken_after,
        "Contrôle de fidélité seulement : le Kenya n'est pas ajouté (le jeu reste à 109).",
    )
    ken.save(ART / "avant-apres-KEN.png")
    featured.append(ken)
    board = Image.new("RGB", (featured[0].size[0], sum(im.size[1] + 12 for im in featured) + 8), (10, 10, 12))
    y = 8
    for im in featured:
        board.paste(im, (0, y))
        y += im.size[1] + 12
    board.save(ART / "avant-apres-cinq.png")

    cell_w, cell_h = 180, 132
    cols_n = 10
    label = 22

    def grid(title, cell_fn, path):
        rows_n = (len(rows) + cols_n - 1) // cols_n
        sheet = Image.new("RGB", (cols_n * cell_w, rows_n * (cell_h + label) + 44), (14, 14, 18))
        dr = ImageDraw.Draw(sheet)
        dr.text((8, 10), title, fill=(235, 235, 235), font=f_title)
        for i, (code, _name, cols) in enumerate(rows):
            r, c = divmod(i, cols_n)
            x = c * cell_w
            yy = 44 + r * (cell_h + label)
            im = cell_fn(code, cols).convert("RGB")
            sheet.paste(im, (x + 6, yy))
            dr.text((x + 8, yy + cell_h - 2), code, fill=(220, 220, 220), font=f_small)
        sheet.save(path)
        print("planche", path, sheet.size)

    grid(
        "AVANT — 109 nations, bandes verticales (pg_noc_colors)",
        lambda code, cols: stripe(cols, cell_w - 12, cell_h - 8),
        ART / "avant-109.png",
    )
    grid(
        "APRÈS — 109 drapeaux officiels, proportions conservées",
        lambda code, cols: fit(by_code[code], cell_w - 12, cell_h - 8),
        ART / "apres-109.png",
    )


def main():
    rows = noc_rows()
    codes = [c for c, _, _ in rows]
    print(f"{len(codes)} nations")
    extra = ["KEN"]
    all_codes = codes + extra
    with ThreadPoolExecutor(max_workers=2) as pool:
        futs = {pool.submit(download, c): c for c in all_codes}
        paths = {}
        for fut in as_completed(futs):
            c = futs[fut]
            paths[c] = fut.result()
    images = []
    aspects = []
    seen = {}
    for code in codes:
        key = paths[code].read_bytes()
        if key in seen:
            src = seen[key]
            images.append(src.copy())
            aspects.append(src.size[0] / src.size[1])
            print(f"  {code} réutilise le rendu identique")
            continue
        im = render(code, paths[code])
        seen[key] = im
        images.append(im)
        aspects.append(im.size[0] / im.size[1])
    kenya = render("KEN", paths["KEN"])
    atlas, rects = pack(images)
    # Le partage de pixels identiques (GER/FRG) : on compacte après coup si les images sont égales.
    buf = BytesIO()
    atlas.save(buf, format="PNG", compress_level=9)
    png = buf.getvalue()
    write_c(png, rects, aspects)
    ART.mkdir(parents=True, exist_ok=True)
    atlas.save(ART / "atlas-109.png")
    sheets(rows, images, kenya)
    print("atlas", atlas.size)


if __name__ == "__main__":
    main()
