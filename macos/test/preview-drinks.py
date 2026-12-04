#!/usr/bin/env python3
"""Planches de prévisualisation et étiquettes des boissons de gradins.

Écrit assets/drinks/label-gatorade.png et label-sport.png, puis deux vues
(gros plan, gradins) à partir des positions du cœur C. Pas de GPU.
"""
import os
import struct
import subprocess
import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), "..", ".."))
ART = os.environ.get("DRINK_ART", "/opt/cursor/artifacts")

FONT = {
    "A": ["01110", "10001", "10001", "11111", "10001", "10001", "10001"],
    "C": ["01110", "10001", "10000", "10000", "10000", "10001", "01110"],
    "D": ["11110", "10001", "10001", "10001", "10001", "10001", "11110"],
    "E": ["11111", "10000", "10000", "11110", "10000", "10000", "11111"],
    "G": ["01111", "10000", "10000", "10111", "10001", "10001", "01110"],
    "I": ["11111", "00100", "00100", "00100", "00100", "00100", "11111"],
    "K": ["10001", "10010", "10100", "11000", "10100", "10010", "10001"],
    "N": ["10001", "11001", "10101", "10011", "10001", "10001", "10001"],
    "O": ["01110", "10001", "10001", "10001", "10001", "10001", "01110"],
    "P": ["11110", "10001", "10001", "11110", "10000", "10000", "10000"],
    "R": ["11110", "10001", "10001", "11110", "10100", "10010", "10001"],
    "S": ["01111", "10000", "10000", "01110", "00001", "00001", "11110"],
    "T": ["11111", "00100", "00100", "00100", "00100", "00100", "00100"],
    "U": ["10001", "10001", "10001", "10001", "10001", "10001", "01110"],
}


def write_png(path, w, h, rgba):
    def chunk(tag, data):
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", zlib.crc32(tag + data) & 0xFFFFFFFF)

    raw = bytearray()
    stride = w * 4
    for y in range(h):
        raw.append(0)
        raw += rgba[y * stride:(y + 1) * stride]
    png = b"\x89PNG\r\n\x1a\n"
    png += chunk(b"IHDR", struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0))
    png += chunk(b"IDAT", zlib.compress(bytes(raw), 9))
    png += chunk(b"IEND", b"")
    os.makedirs(os.path.dirname(path), exist_ok=True)
    with open(path, "wb") as f:
        f.write(png)


def text_mask(words, scale):
    rows = []
    for r in range(7):
        line = ""
        for ch in words:
            if ch == " ":
                line += "00"
                continue
            line += FONT[ch][r] + "0"
        rows.append(line)
    w = len(rows[0]) * scale
    h = 7 * scale
    pix = bytearray(w * h)
    for r, line in enumerate(rows):
        for c, bit in enumerate(line):
            if bit != "1":
                continue
            for dy in range(scale):
                for dx in range(scale):
                    pix[(r * scale + dy) * w + c * scale + dx] = 1
    return w, h, pix


def fill_label(w, h, bg, words, bolt):
    img = bytearray(bg * (w * h))
    def setp(x, y, c):
        if 0 <= x < w and 0 <= y < h:
            i = (y * w + x) * 4
            img[i:i + 4] = bytes(c)

    if bolt:
        # Éclair en deux traits qui se croisent, comme le logo historique.
        pts = [(0.22, 0.10), (0.13, 0.48), (0.24, 0.46), (0.13, 0.90)]
        for y in range(int(h * 0.10), int(h * 0.90)):
            t = (y / h - 0.10) / 0.80
            seg = 0 if t < 0.46 else 1
            u = t / 0.46 if seg == 0 else (t - 0.46) / 0.54
            a, b = pts[seg * 2], pts[seg * 2 + 1]
            cx = (a[0] + (b[0] - a[0]) * u) * w
            half = w * 0.028
            for x in range(int(cx - half), int(cx + half)):
                setp(x, y, (255, 255, 255, 255))

    tw, th, mask = text_mask(words, 7 if len(words) < 10 else 6)
    ox = (w - tw) // 2 + (28 if bolt else 0)
    oy = (h - th) // 2
    for y in range(th):
        for x in range(tw):
            if not mask[y * tw + x]:
                continue
            for dx in (-1, 0, 1):
                for dy in (-1, 0, 1):
                    setp(ox + x + dx, oy + y + dy, (40, 18, 8, 255) if bolt else (8, 16, 32, 255))
    for y in range(th):
        for x in range(tw):
            if mask[y * tw + x]:
                setp(ox + x, oy + y, (255, 255, 255, 255))
    # Liseré clair en haut, comme un plastique sous les projecteurs.
    for x in range(w):
        setp(x, 2, (255, 255, 255, 180))
        setp(x, 3, (255, 255, 255, 90))
    return img


def write_labels():
    out = os.path.join(ROOT, "assets", "drinks")
    os.makedirs(out, exist_ok=True)
    write_png(os.path.join(out, "label-gatorade.png"), 512, 256,
              fill_label(512, 256, (241, 90, 16, 255), "GATORADE", True))
    write_png(os.path.join(out, "label-sport.png"), 512, 256,
              fill_label(512, 256, (10, 36, 64, 255), "SPORT DRINK", False))


LIQ = {
    0: (255, 112, 24),
    1: (186, 230, 48),
    2: (48, 96, 255),
    3: (255, 148, 36),
    4: (232, 196, 84),
    5: (120, 36, 176),
}


class Canvas:
    def __init__(self, w, h):
        self.w = w
        self.h = h
        self.px = bytearray([12, 16, 28, 255]) * (w * h)

    def blend(self, x, y, w, h, rgb, a=255):
        if w <= 0 or h <= 0 or a <= 0:
            return
        x0 = max(0, x)
        y0 = max(0, y)
        x1 = min(self.w, x + w)
        y1 = min(self.h, y + h)
        if x0 >= x1 or y0 >= y1:
            return
        sr, sg, sb = rgb
        ia = a / 255.0
        for yy in range(y0, y1):
            row = yy * self.w
            for xx in range(x0, x1):
                i = (row + xx) * 4
                self.px[i] = int(self.px[i] * (1 - ia) + sr * ia)
                self.px[i + 1] = int(self.px[i + 1] * (1 - ia) + sg * ia)
                self.px[i + 2] = int(self.px[i + 2] * (1 - ia) + sb * ia)

    def shade(self, y0, y1, top, bot):
        if y1 <= y0:
            return
        for y in range(max(0, y0), min(self.h, y1)):
            t = (y - y0) / max(1, y1 - y0)
            c = tuple(int(top[i] * (1 - t) + bot[i] * t) for i in range(3))
            self.blend(0, y, self.w, 1, c)


def load_scene():
    src = os.path.join(ROOT, "macos", "test", "preview-drinks-dump.c")
    binp = os.path.join(ROOT, "core", "build", "preview-drinks")
    os.makedirs(os.path.dirname(binp), exist_ok=True)
    subprocess.check_call([
        "gcc", "-std=c11", "-O2", "-I", os.path.join(ROOT, "core", "include"),
        "-o", binp, src,
        os.path.join(ROOT, "core", "src", "drinks.c"),
        os.path.join(ROOT, "core", "src", "stands.c"),
        "-lm",
    ])
    text = subprocess.check_output([binp], text=True)
    seats, drinks, coolers = [], [], []
    for line in text.splitlines():
        p = line.split()
        if p[0] == "SEAT":
            seats.append(dict(row=int(p[1]), file=int(p[2]), slot=int(p[3]),
                              x=float(p[4]), y=float(p[5]), z=float(p[6]),
                              lod=int(p[7]), section=int(p[8])))
        elif p[0] == "DRINK":
            drinks.append(dict(kind=int(p[1]), brand=int(p[2]), liquid=int(p[3]),
                               place=int(p[4]), x=float(p[5]), y=float(p[6]), z=float(p[7]),
                               h=float(p[8]), vis=int(p[9]), row=int(p[10]), file=int(p[11])))
        elif p[0] == "COOLER":
            coolers.append((float(p[1]), float(p[2]), float(p[3])))
    return seats, drinks, coolers


def project(cam, f, pt, w, h):
    x, y, z = pt
    dx = x - cam[0]
    dy = y - cam[1]
    dz = z - cam[2]
    depth = -dx
    if depth < 0.35:
        return None
    return (w * 0.5 + dz / depth * f, h * 0.55 - dy / depth * f, depth)


def box(cv, cam, f, cx, cy, cz, sx, sy, sz, rgb, a=255):
    corners = []
    for dx in (-sx * 0.5, sx * 0.5):
        for dy in (-sy * 0.5, sy * 0.5):
            for dz in (-sz * 0.5, sz * 0.5):
                p = project(cam, f, (cx + dx, cy + dy, cz + dz), cv.w, cv.h)
                if p is None:
                    return
                corners.append(p)
    xs = [p[0] for p in corners]
    ys = [p[1] for p in corners]
    x0, x1 = int(min(xs)), int(max(xs)) + 1
    y0, y1 = int(min(ys)), int(max(ys)) + 1
    cv.blend(x0, y0, max(1, x1 - x0), max(1, y1 - y0), rgb, a)


def person(cv, cam, f, seat, held):
    x, z = seat["x"], seat["z"]
    y = seat["y"]
    skin = (214, 164, 122) if (seat["slot"] % 3) else (168, 112, 78)
    if seat["slot"] % 5 == 0:
        skin = (96, 64, 46)
    shirt = [(180, 32, 40), (32, 72, 170), (20, 90, 60), (210, 170, 40)][seat["section"] % 4]
    box(cv, cam, f, x, y + 0.42, z, 0.22, 0.70, 0.16, (40, 44, 62))
    box(cv, cam, f, x, y + 1.05, z, 0.34, 0.48, 0.20, shirt)
    box(cv, cam, f, x, y + 1.48, z, 0.20, 0.22, 0.20, skin)
    if held:
        box(cv, cam, f, x, y + 1.15, z - 0.16, 0.08, 0.42, 0.08, skin)


def drink_glyph(cv, cam, f, d, seat, scale=1.0):
    col = LIQ[d["liquid"]]
    kind, place = d["kind"], d["place"]
    if place == 0 and seat is not None:
        x, z = seat["x"] + 0.06, seat["z"] - 0.22
        y = seat["y"] + 1.22
    else:
        x, y, z = d["x"], d["y"], d["z"]
    h = d["h"] * scale
    w = 0.07 * scale
    if kind == 2:
        wall = (240, 96, 18) if d["brand"] == 0 else (236, 242, 246)
        box(cv, cam, f, x, y, z, w * 0.85, h * 0.62, w * 0.85, col, 230)
        box(cv, cam, f, x, y, z, w, h, w, wall, 210 if d["brand"] == 0 else 140)
    elif kind == 3:
        box(cv, cam, f, x, y, z, w, h, w * 0.7, (236, 228, 210))
        box(cv, cam, f, x, y - h * 0.05, z, w * 0.55, h * 0.45, w * 0.2, col, 230)
    else:
        box(cv, cam, f, x, y - h * 0.08, z, w * 0.72, h * 0.62, w * 0.72, col, 230)
        box(cv, cam, f, x, y, z, w, h * 0.82, w, (230, 238, 242), 110)
        box(cv, cam, f, x, y + h * 0.42, z, w * 0.55, h * 0.12, w * 0.55, (248, 248, 246))
        box(cv, cam, f, x, y + h * 0.02, z, w * 0.78, h * 0.22, w * 0.15,
            (241, 90, 16) if d["brand"] == 0 else (10, 36, 64))


def render_wide(seats, drinks, coolers):
    cv = Canvas(1680, 940)
    cv.shade(0, 420, (18, 28, 52), (8, 10, 18))
    cv.shade(420, 940, (8, 10, 18), (28, 22, 16))
    cam = (-24.0, 6.2, 0.0)
    f = 720
    by_key = {(s["row"], s["file"], s["slot"]): s for s in seats}
    # Plancher des rangs proches, du fond vers l'avant.
    for row in range(11, -1, -1):
        for s in seats:
            if s["row"] != row or s["file"] != 0 or s["slot"] % 11 != 5:
                continue
            box(cv, cam, f, s["x"] - 0.15, s["y"], s["z"], 0.75, 0.05, 5.6, (72, 62, 50))
            box(cv, cam, f, s["x"] + 0.28, s["y"] + 0.02, s["z"], 0.06, 0.03, 5.4, (120, 98, 70))
    seen = set()
    for s in seats:
        if s["row"] != 0 or s["file"] != 0 or s["section"] in seen:
            continue
        seen.add(s["section"])
        box(cv, cam, f, s["x"] + 0.55, s["y"] + 0.48, s["z"], 0.06, 0.96, 5.6, (176, 182, 190))
    order = sorted(seats, key=lambda s: s["x"])  # loin d'abord (x plus petit)
    drink_at = {}
    for d in drinks:
        if not d["vis"]:
            continue
        drink_at.setdefault((d["row"], d["file"]), []).append(d)
    # Associe chaque verre au siège le plus proche en z sur ce rang et cette file.
    for s in order:
        if s["row"] > 10:
            continue
        held = None
        for d in drinks:
            if d["vis"] and d["row"] == s["row"] and d["file"] == s["file"] and abs(d["z"] - s["z"]) < 0.22:
                if d["place"] == 0:
                    held = d
                else:
                    drink_glyph(cv, cam, f, d, None, 1.35)
        person(cv, cam, f, s, held is not None)
        if held:
            drink_glyph(cv, cam, f, held, s, 1.35)
    for d in drinks:
        if not d["vis"]:
            continue
        col = LIQ[d["liquid"]]
        p = project(cam, f, (d["x"], d["y"] + 0.05, d["z"]), cv.w, cv.h)
        if p is None:
            continue
        sx, sy, depth = p
        pw = max(5, int(18 / depth * 8))
        ph = max(8, int(28 / depth * 8))
        cv.blend(int(sx - pw / 2), int(sy - ph), pw, ph, col, 235)
    for x, y, z in coolers:
        box(cv, cam, f, x, 0.18, z, 0.50, 0.36, 0.34, (240, 98, 20))
        box(cv, cam, f, x, 0.38, z, 0.48, 0.06, 0.32, (245, 245, 242))
        box(cv, cam, f, x, 0.20, z + 0.18, 0.28, 0.12, 0.02, (255, 255, 255))
    write_png(os.path.join(ART, "gradins-boissons.png"), cv.w, cv.h, cv.px)


def render_close(seats, drinks):
    """Quatre buveurs réels, rapprochés pour le cadre. Couleurs et récipients inchangés."""
    cv = Canvas(1400, 900)
    cv.shade(0, 480, (14, 22, 44), (10, 12, 22))
    cv.shade(480, 900, (36, 28, 18), (18, 14, 12))
    helds = [d for d in drinks if d["place"] == 0 and d["vis"] and d["row"] <= 2]
    picked = []
    seen = set()
    for d in helds:
        key = (d["kind"], d["liquid"])
        if key in seen:
            continue
        seen.add(key)
        picked.append(d)
        if len(picked) == 4:
            break
    if len(picked) < 4:
        picked = helds[:4]
    x = next(s["x"] for s in seats if s["row"] == picked[0]["row"])
    cam = (x + 2.15, 1.42, 0.0)
    f = 1100
    for i, d in enumerate(picked):
        z = -0.20 + i * 0.42
        seat = dict(x=x, y=0.0, z=z, slot=i, section=i % 4)
        person(cv, cam, f, seat, True)
        staged = dict(d)
        staged["z"] = z
        drink_glyph(cv, cam, f, staged, seat, 1.65)
    box(cv, cam, f, x + 0.42, 0.02, 0.0, 0.10, 0.04, 3.4, (110, 92, 64))
    write_png(os.path.join(ART, "fans-bouteilles.png"), cv.w, cv.h, cv.px)


def main():
    os.makedirs(ART, exist_ok=True)
    write_labels()
    seats, drinks, coolers = load_scene()
    render_wide(seats, drinks, coolers)
    render_close(seats, drinks)
    vis = sum(1 for d in drinks if d["vis"])
    print(f"planches : {len(drinks)} verres, {vis} dessinés, {len(coolers)} glacières")


if __name__ == "__main__":
    main()
