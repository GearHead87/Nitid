#!/usr/bin/env python3
"""Picture checks for the subtitle tests (window captures, PPM).

  img.py diff A B          where A differs from B: changed pixels and their box (x0,y0-x1,y1), or "none"
                           (rows 0-59 are left out: nitid draws its short notices there, e.g. "subtitles: ...")
  img.py white A [y0]      pure white (255,255,255) pixels below row y0 (default: the lower third)
  img.py same A B          identical below row 60? (bit for bit)
"""
import sys
import numpy as np
from PIL import Image

def load(p):
    return np.asarray(Image.open(p).convert("RGB")).astype(np.int16)

cmd = sys.argv[1]
if cmd == "diff":
    a, b = load(sys.argv[2]), load(sys.argv[3])
    d = np.abs(a - b).sum(axis=2) > 24
    d[:60] = False
    n = int(d.sum())
    if n == 0:
        print("none")
    else:
        ys, xs = np.where(d)
        print(f"{n} px, box {xs.min()},{ys.min()}-{xs.max()},{ys.max()} ({xs.max() - xs.min() + 1}x{ys.max() - ys.min() + 1})")
elif cmd == "white":
    a = load(sys.argv[2])
    y0 = int(sys.argv[3]) if len(sys.argv) > 3 else a.shape[0] * 2 // 3
    print(int((a[y0:] == 255).all(axis=2).sum()))
elif cmd == "same":
    a, b = load(sys.argv[2])[60:], load(sys.argv[3])[60:]  # (below nitid's notices)
    print("identical (bit for bit)" if a.shape == b.shape and (a == b).all() else f"differ: {int((np.abs(a - b).sum(axis=2) > 0).sum())} px")
