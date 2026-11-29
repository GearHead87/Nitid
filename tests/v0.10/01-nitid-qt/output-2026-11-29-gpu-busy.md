nitid 0.9.0, nitid-qt 0.9.0, Qt 6.12.0-4

### A. Text

| Output | nitid vs nitid-qt |
|---|---|
| --help (program name replaced) | identical (110 lines) |
| --keys | identical |

### B. Picture without controls (--capture-at; frame generation off)

| Case | nitid vs nitid-qt |
|---|---|
| sintel 1080p in 1280x720 (letterboxed) | identical (bit for bit) |
| 540p, VSR high to 1280x720 | identical (bit for bit) |
| compare view, FSR, split 0.3 | identical (bit for bit) |

### C. Scripted run: terminal output (numbers masked)

| Lines (nitid / nitid-qt) | Masked output | Keys acted (nitid-qt) |
|---|---|---|
| 106 / 107 | **DIFFERENT** | 19 of 19 |

```diff
21a22
> [nitid info] frame generation can't keep up (N ms per frame): one frame every N refreshes
```

nitid-qt's lines (presets, recording, keys):
```
test key V at 10.97 s
test key B at 11.47 s
test key G at 11.97 s
test key H at 12.43 s
test key X at 12.93 s
test key C at 13.43 s
test key K at 13.93 s
Preset: Clean
test key K at 14.47 s
Preset: Film
test key F9 at 14.96 s
Recording to /tmp/nitid-v010-01/rec.qt/nitid-2026-11-29-212614.mkv
test pause at 15.96 s for 0.50 s
test key F9 at 16.46 s
Recording saved: /tmp/nitid-v010-01/rec.qt/nitid-2026-11-29-212614.mkv (189 frames, 1.5 s, 0.4 MB, sound copied (aac, from 14.970 s))
test key P at 16.97 s
test key I at 17.47 s
test key Tab at 17.97 s
test key F1 at 18.47 s
test key S at 18.97 s
test key N at 19.46 s
test key M at 19.96 s
test key , at 20.46 s
test key . at 20.96 s
test seek: 21.46 s -> 20.00 s
```

### D. The interface (panels opened by keys; Qt's grab of Nitid's window)

| Image | What it shows | Saved |
|---|---|---|
| interface-1.jpg | settings (P) and stats (I) panels, control bar | yes |
| interface-2.jpg | settings with two DLSS 5 layers (tabs) | yes |
| interface-3.jpg | the keys panel (F1) | yes |
| (no file) | the open screen, 3 s | exit 0 |

### E. Pacing (sintel 1080p from 12 s, 1280x720, 12 s)

nitid: missed refreshes from present-wait; nitid-qt: gaps > 1.5 refreshes between its frames (Qt owns the swapchain).

| App | Frame generation | Run | Display fps | Missed refreshes | Output frames (generated) |
|---|---|---|---|---|---|
| nitid | per refresh | 1 | 200.6 | 102 | 2297 output frames (2224 generated) |
| nitid-qt | per refresh | 1 | 167.8 | 21 | 1994 output frames (551 generated) |
| nitid | off | 1 | 165.0 | 3 | 1975 output frames (0 generated) |
| nitid-qt | off | 1 | 164.9 | 7 | 1969 output frames (0 generated) |
| nitid | per refresh | 2 | 188.0 | 5 | 2243 output frames (2178 generated) |
| nitid-qt | per refresh | 2 | 200.8 | 15 | 2264 output frames (2238 generated) |
| nitid | off | 2 | 269.9 | 6 | 3144 output frames (0 generated) |
| nitid-qt | off | 2 | 197.2 | 10 | 2459 output frames (0 generated) |

### F. Recording (--record, sintel from 14 s, 6 s, VSR + frame gen per refresh, sound)

| App | Frames | Size | Duration | Sound |
|---|---|---|---|---|
| nitid | 1113 | 1920x1080 | 6.80 s | aac |
| nitid-qt | 1140 | 1920x1080 | 7.08 s | aac |

### G. Live input (PipeWire test pattern 1280x720 at 60 fps, 10 s)

| App | Frames in | Output frames | Capture -> screen | Display fps | Missed refreshes |
|---|---|---|---|---|---|
| nitid | 0.0 fps | 0 output frames | 0.0 ms | 245.9 | 37 |
| nitid-qt | 60.1 fps | 2626 output frames | 26.1 ms | 278.3 | 1 |

### H. Fullscreen and back, panels while playing (validation on)

| Exit code | Keys acted | Output frames | Validation: Nitid's / Qt 6.12.0's PREINITIALIZED | Missed refreshes |
|---|---|---|---|---|
| 0 | 6 of 6 | 1632 output frames | 0 / 18 | 13 |

### I. DLSS 5, two layers (default + cinematic), 10 s

- nitid: DLSS 5 x2 (default + cinematic) 19.72 ms (GPU 17.66); 196.0 fps measured, 32 missed refreshes
- nitid-qt: DLSS 5 x2 (default + cinematic) 19.69 ms (GPU 17.58); 184.8 fps measured, 47 missed refreshes
- helper processes left: 0
exit 0
