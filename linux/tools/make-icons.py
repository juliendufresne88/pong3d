#!/usr/bin/env python3
"""Icônes PNG 256x256 pour Pong 3D et Nibbles 3D (Krackhead Productions)."""
import os
import struct
import zlib

ROOT = os.path.abspath(os.path.join(os.path.dirname(__file__), ".."))
OUT = os.path.join(ROOT, "icons")


def write_png(path, w, h, rgba):
    def chunk(tag, data):
        crc = zlib.crc32(tag + data) & 0xFFFFFFFF
        return struct.pack(">I", len(data)) + tag + data + struct.pack(">I", crc)

    raw = b"".join(b"\x00" + rgba[y * w * 4 : (y + 1) * w * 4] for y in range(h))
    ihdr = struct.pack(">IIBBBBB", w, h, 8, 6, 0, 0, 0)
    png = (
        b"\x89PNG\r\n\x1a\n"
        + chunk(b"IHDR", ihdr)
        + chunk(b"IDAT", zlib.compress(raw, 9))
        + chunk(b"IEND", b"")
    )
    with open(path, "wb") as f:
        f.write(png)


def put(px, w, x, y, r, g, b, a=255):
    if 0 <= x < w and 0 <= y < w:
        i = (y * w + x) * 4
        px[i : i + 4] = bytes((r, g, b, a))


def fill_rect(px, w, x0, y0, x1, y1, col):
    for y in range(y0, y1):
        for x in range(x0, x1):
            put(px, w, x, y, *col)


def fill_circle(px, w, cx, cy, rad, col):
    r2 = rad * rad
    for y in range(cy - rad, cy + rad + 1):
        for x in range(cx - rad, cx + rad + 1):
            if (x - cx) * (x - cx) + (y - cy) * (y - cy) <= r2:
                put(px, w, x, y, *col)


def pong_icon():
    w = 256
    px = bytearray(w * w * 4)
    for y in range(w):
        t = y / (w - 1)
        r = int(8 + 18 * t)
        g = int(6 + 10 * t)
        b = int(28 + 40 * t)
        for x in range(w):
            put(px, w, x, y, r, g, b, 255)
    fill_rect(px, w, 28, 48, 228, 208, (18, 22, 48, 255))
    fill_rect(px, w, 36, 56, 220, 200, (12, 90, 140, 255))
    fill_rect(px, w, 124, 56, 132, 200, (180, 240, 255, 255))
    fill_rect(px, w, 48, 96, 64, 160, (0, 240, 255, 255))
    fill_rect(px, w, 192, 88, 208, 168, (255, 60, 180, 255))
    fill_circle(px, w, 128, 118, 16, (255, 255, 255, 255))
    fill_circle(px, w, 128, 118, 10, (255, 230, 90, 255))
    fill_rect(px, w, 70, 214, 186, 228, (255, 210, 70, 255))
    return px


def nibbles_icon():
    w = 256
    px = bytearray(w * w * 4)
    for y in range(w):
        t = y / (w - 1)
        r = int(10 + 8 * t)
        g = int(18 + 20 * t)
        b = int(12 + 10 * t)
        for x in range(w):
            put(px, w, x, y, r, g, b, 255)
    fill_rect(px, w, 32, 40, 224, 216, (16, 48, 28, 255))
    for i in range(6):
        x = 56 + i * 22
        y = 120 + (8 if i % 2 else -8)
        fill_circle(px, w, x, y, 14, (40, 210, 90, 255))
        fill_circle(px, w, x, y, 8, (180, 255, 120, 255))
    fill_circle(px, w, 188, 112, 18, (60, 230, 100, 255))
    fill_circle(px, w, 196, 106, 4, (10, 20, 10, 255))
    fill_circle(px, w, 168, 64, 12, (40, 40, 48, 255))
    fill_rect(px, w, 150, 58, 186, 64, (40, 40, 48, 255))
    fill_rect(px, w, 70, 222, 186, 236, (180, 255, 90, 255))
    return px


def main():
    os.makedirs(OUT, exist_ok=True)
    write_png(os.path.join(OUT, "pong3d.png"), 256, 256, pong_icon())
    write_png(os.path.join(OUT, "nibbles3d.png"), 256, 256, nibbles_icon())
    print("icônes écrites dans", OUT)


if __name__ == "__main__":
    main()
