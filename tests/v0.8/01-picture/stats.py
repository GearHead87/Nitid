#!/usr/bin/env python3
"""Picture statistics of one frame of a video (via ffmpeg), for tests/v0.8/01:
   stats.py <video> <frame index> [w h]  ->  mean luma, luma std dev, mean saturation, mean R - B, detail
   (detail = mean absolute Laplacian of luma, higher = sharper), and the share of 'mid' pixels on an edge test
   (values strictly between 8 and 247)."""
import subprocess
import sys

import numpy as np

path, idx = sys.argv[1], int(sys.argv[2])
probe = subprocess.run(["ffprobe", "-v", "error", "-select_streams", "v:0", "-show_entries", "stream=width,height",
                        "-of", "csv=p=0", path], capture_output=True, text=True, check=True).stdout.split(",")
w, h = int(probe[0]), int(probe[1])
raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-vf", f"select=eq(n\\,{idx})", "-frames:v", "1",
                      "-f", "rawvideo", "-pix_fmt", "rgb24", "-"], capture_output=True, check=True).stdout
img = np.frombuffer(raw, np.uint8).reshape(h, w, 3).astype(np.float64) / 255.0
r, g, b = img[..., 0], img[..., 1], img[..., 2]
y = 0.299 * r + 0.587 * g + 0.114 * b
mx, mn = img.max(axis=2), img.min(axis=2)
sat = np.where(mx > 0, (mx - mn) / np.maximum(mx, 1e-6), 0)
lap = np.abs(4 * y[1:-1, 1:-1] - y[:-2, 1:-1] - y[2:, 1:-1] - y[1:-1, :-2] - y[1:-1, 2:])
mid = np.mean((y > 8 / 255) & (y < 247 / 255))
print(f"{y.mean():.4f} {y.std():.4f} {sat.mean():.4f} {(r - b).mean():+.4f} {lap.mean():.5f} {mid:.5f}")
