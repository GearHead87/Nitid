#!/usr/bin/env python3
"""Sound offset of an exported file against the source: av_offset.py <export> <source> <start s> <seconds>.
Decodes both to mono 8 kHz and cross-correlates; prints the offset (ms, + = the export's sound is late) and the
correlation peak (1.0 = identical shape)."""
import subprocess
import sys

import numpy as np


def pcm(path, start, dur):
    # aresample=first_pts=0: the sound starts at time 0 (padded with silence up to the first packet's time), else
    # the decoded PCM would start at the first packet, up to one AAC frame (21 ms) after the cut.
    args = ["ffmpeg", "-v", "error"] + (["-ss", str(start)] if start else []) + ["-i", path, "-t", str(dur), "-vn",
                                                                                  "-af", "aresample=first_pts=0",
                                                                                  "-ac", "1", "-ar", "8000", "-f", "f32le", "-"]
    return np.frombuffer(subprocess.run(args, capture_output=True, check=True).stdout, np.float32)


exp, src = pcm(sys.argv[1], 0, float(sys.argv[4])), pcm(sys.argv[2], float(sys.argv[3]), float(sys.argv[4]))
n = min(len(exp), len(src))
a, b = exp[:n] - exp[:n].mean(), src[:n] - src[:n].mean()
f = np.fft.rfft(np.concatenate([a, np.zeros(n)])) * np.conj(np.fft.rfft(np.concatenate([b, np.zeros(n)])))
c = np.fft.irfft(f)
c = np.concatenate([c[-n + 1:], c[:n]])
lag = int(np.argmax(c)) - (n - 1)
peak = c.max() / (np.sqrt((a * a).sum() * (b * b).sum()) + 1e-12)
print(f"{lag / 8.0:+.1f} {peak:.3f}")
