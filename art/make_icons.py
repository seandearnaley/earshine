#!/usr/bin/env python3
"""Makes art/icons from the drawings beside this file. Needs rsvg-convert, and iconutil (macOS):  python3 art/make_icons.py

Small icons are drawings of their own: a big one that is made small loses its rings and its rim.
"""
import pathlib
import struct
import subprocess
import tempfile
import zlib

ART = pathlib.Path(__file__).resolve().parent
OUT = ART / "icons"
# A Mac wants air around its icons. Elsewhere they fill their place, with just the shadow's room around them.
FULL = "70 78 884 884"


def drawing(size):
    return next(n for n, upto in ((16, 20), (32, 40), (64, 64), (1024, 1024)) if size <= upto)


def png(size, mac=False):
    svg = (ART / f"earthshine-{drawing(size)}.svg").read_text(encoding="utf-8")
    if drawing(size) == 1024 and not mac:
        svg = svg.replace('viewBox="0 0 1024 1024"', f'viewBox="{FULL}"', 1)
    return subprocess.run(["rsvg-convert", "-w", str(size), "-h", str(size)], input=svg.encode(), capture_output=True, check=True).stdout


def dots(data):
    """Rows of red, green, blue and opacity out of a PNG of rsvg-convert's kind."""
    at, packed = 8, b""
    while at < len(data):
        size, kind = struct.unpack_from(">I4s", data, at)
        if kind == b"IHDR":
            w, h, deep, colour, _, _, laced = struct.unpack_from(">IIBBBBB", data, at + 8)
            assert (deep, colour, laced) == (8, 6, 0)
        elif kind == b"IDAT":
            packed += data[at + 8:at + 8 + size]
        at += size + 12
    raw, last, rows = zlib.decompress(packed), bytes(w * 4), []
    for y in range(h):
        line = raw[y * (w * 4 + 1):(y + 1) * (w * 4 + 1)]
        row = bytearray(line[1:])
        for x in range(w * 4):
            a, b, c = row[x - 4] if x >= 4 else 0, last[x], last[x - 4] if x >= 4 else 0
            near = min((abs(b - c), 0, a), (abs(a - c), 1, b), (abs(a + b - 2 * c), 2, c))[2]
            row[x] = (row[x] + (0, a, b, (a + b) // 2, near)[line[0]]) & 255
        rows.append(bytes(row))
        last = row
    return rows


def old_kind(size):
    """A picture as icons had it before PNG. Installers and older parts of Windows read no other below 256."""
    rows = dots(png(size))
    head = struct.pack("<IiiHHIIiiII", 40, size, size * 2, 1, 32, 0, 0, 0, 0, 0, 0)
    blue_first = b"".join(bytes(r[x + i] for x in range(0, size * 4, 4) for i in (2, 1, 0, 3)) for r in reversed(rows))
    wide = (size + 31) // 32 * 4
    mask = b"".join(sum(0 if r[x * 4 + 3] else 1 << (size - 1 - x) for x in range(size)).__lshift__(wide * 8 - size).to_bytes(wide, "big") for r in reversed(rows))
    return head + blue_first + mask


def ico(path, sizes):
    pictures = [png(s) if s == 256 else old_kind(s) for s in sizes]
    at, listed = 6 + 16 * len(sizes), b""
    for s, p in zip(sizes, pictures):
        listed += struct.pack("<BBBBHHII", s % 256, s % 256, 0, 0, 1, 32, len(p), at)
        at += len(p)
    path.write_bytes(struct.pack("<HHH", 0, 1, len(sizes)) + listed + b"".join(pictures))


def icns(path):
    with tempfile.TemporaryDirectory() as box:
        folder = pathlib.Path(box) / "Earshine.iconset"
        folder.mkdir()
        for points in (16, 32, 128, 256, 512):
            for times in (1, 2):
                (folder / f"icon_{points}x{points}{'@2x' if times == 2 else ''}.png").write_bytes(png(points * times, mac=True))
        subprocess.run(["iconutil", "-c", "icns", "-o", str(path), str(folder)], check=True)


OUT.mkdir(exist_ok=True)
for n in (16, 32, 48, 64, 128, 256, 512):
    (OUT / f"{n}.png").write_bytes(png(n))
ico(OUT / "Earshine.ico", (16, 20, 24, 32, 40, 48, 64, 128, 256))
icns(OUT / "Earshine.icns")
for f in sorted(OUT.iterdir()):
    print(f"{f.stat().st_size:8} {f.name}")
