#!/usr/bin/env python3
"""match.py <camera capture> <frame index> <source video> <first> <last>: the source frame (in [first, last]) that
best matches one frame read from the camera, and the PSNR (RGB) of that match. Both are scaled to 960x540."""
import subprocess
import sys

import numpy as np


def frames(path, first, last):
    vf = f"select=between(n\\,{first}\\,{last}),scale=960:540:flags=area"
    raw = subprocess.run(["ffmpeg", "-v", "error", "-i", path, "-vf", vf, "-fps_mode", "passthrough", "-f", "rawvideo", "-pix_fmt", "rgb24", "-"],
                         capture_output=True, check=True).stdout
    return np.frombuffer(raw, np.uint8).reshape(-1, 540, 960, 3).astype(np.float64)


cam = frames(sys.argv[1], int(sys.argv[2]), int(sys.argv[2]))[0]
src = frames(sys.argv[3], int(sys.argv[4]), int(sys.argv[5]))
best = max(range(len(src)), key=lambda i: -np.mean((src[i] - cam) ** 2))
mse = np.mean((src[best] - cam) ** 2)
print(f"{int(sys.argv[4]) + best} {10 * np.log10(255 ** 2 / max(mse, 1e-9)):.2f}")
