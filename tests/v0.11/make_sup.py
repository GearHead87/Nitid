#!/usr/bin/env python3
"""Writes a small PGS (.sup) file for the subtitle tests: boxes on a 1920x1080 canvas.

    make_sup.py out.sup START:END:LABEL [...]      (seconds; LABEL only picks the box's width)

Each event: a white box with a black border near the bottom centre, shown from START, cleared at END. No text: the
tests only need a picture subtitle with a known place, size and timing."""
import struct, sys

def seg(pts, kind, data):
    t = int(pts * 90000)
    return b"PG" + struct.pack(">IIBH", t, t, kind, len(data)) + data

def rle(rows):
    out = bytearray()
    for row in rows:
        i = 0
        while i < len(row):
            c = row[i]; n = 1
            while i + n < len(row) and row[i + n] == c and n < 16383: n += 1
            if c == 0:
                out += bytes([0, n]) if n < 64 else bytes([0, 0x40 | (n >> 8), n & 255])
            elif n < 3:
                out += bytes([c]) * n
            else:
                out += bytes([0, 0x80 | n, c]) if n < 64 else bytes([0, 0xC0 | (n >> 8), n & 255, c])
            i += n
        out += b"\x00\x00"
    return bytes(out)

def event(start, end, width, number):
    W, H, h = 1920, 1080, 90
    x, y = (W - width) // 2, 930
    rows = []
    for r in range(h):
        if r < 6 or r >= h - 6: rows.append([2] * width)
        else: rows.append([2] * 6 + [1] * (width - 12) + [2] * 6)
    data = rle(rows)
    pcs = struct.pack(">HHBHBBBB", W, H, 0x10, number * 2, 0x80, 0, 0, 1) + struct.pack(">HBBHH", 0, 0, 0, x, y)
    wds = struct.pack(">BBHHHH", 1, 0, x, y, width, h)
    pal = bytes([0, 0]) + bytes([1, 235, 128, 128, 255]) + bytes([2, 16, 128, 128, 255])
    ods = struct.pack(">HBB", 0, 0, 0xC0) + (len(data) + 4).to_bytes(3, "big") + struct.pack(">HH", width, h) + data
    out = seg(start, 0x16, pcs) + seg(start, 0x17, wds) + seg(start, 0x14, pal) + seg(start, 0x15, ods) + seg(start, 0x80, b"")
    clr = struct.pack(">HHBHBBBB", W, H, 0x10, number * 2 + 1, 0x00, 0, 0, 0)
    out += seg(end, 0x16, clr) + seg(end, 0x17, wds) + seg(end, 0x80, b"")
    return out

with open(sys.argv[1], "wb") as f:
    for n, spec in enumerate(sys.argv[2:]):
        s, e, label = spec.split(":", 2)
        f.write(event(float(s), float(e), 300 + 40 * len(label), n))
