#!/usr/bin/env python3
"""The tones heard in a recording, in order: "440 Hz 3.5 s -> 880 Hz 2.0 s".

    tones.py FILE.raw          float32 mono 48 kHz (parec --format=float32le --rate=48000 --channels=1 --raw)
    tones.py FILE.raw --main   only the strongest tone of the whole recording

Each 0.1 s window's main frequency (to the nearest 10 Hz); silence and runs shorter than 0.3 s (a switch's edge) are
left out; tones within 2 % of each other count as one (the A/V sync resamples by up to 1 %), named to the nearest
20 Hz.
"""
import sys

import numpy as np

RATE = 48000
WIN = RATE // 10

x = np.fromfile(sys.argv[1], dtype=np.float32)
freqs = []
for i in range(0, len(x) - WIN, WIN):
    w = x[i:i + WIN]
    if np.sqrt(np.mean(w * w)) < 0.005:
        freqs.append(None)
        continue
    spec = np.abs(np.fft.rfft(w * np.hanning(WIN)))
    f = np.fft.rfftfreq(WIN, 1 / RATE)[np.argmax(spec)]
    freqs.append(int(round(f / 10) * 10))

runs = []
for f in freqs:
    if runs and runs[-1][0] == f:
        runs[-1][1] += 1
    else:
        runs.append([f, 1])
runs = [r for r in runs if r[0] is not None and r[1] >= 3]
# One tone even when the A/V sync resamples it by up to 1 % (700 Hz can read 700 / 710): runs within 2 % are merged and
# named by their average, to the nearest 20 Hz (every test tone is a multiple of 20 Hz).
merged = []  # [sum of f * windows, windows]
for f, n in runs:
    if merged and abs(merged[-1][0] / merged[-1][1] - f) <= max(10, 0.02 * f):
        merged[-1][0] += f * n
        merged[-1][1] += n
    else:
        merged.append([f * n, n])
merged = [(int(round(sf / n / 20) * 20), n) for sf, n in merged]

if "--main" in sys.argv:
    print(max(merged, key=lambda r: r[1])[0] if merged else "none")
else:
    print(" -> ".join(f"{f} Hz {n / 10:.1f} s" for f, n in merged) if merged else "silence")
