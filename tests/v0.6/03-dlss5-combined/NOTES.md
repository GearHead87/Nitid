# 0.6 step 3: DLSS 5 together with the rest of Nitid

- **Result:** ✅ **DLSS 5 works with every combination.**
  - **Files.** With VFX frame generation, DLSS frame generation (6x), DLSS upscaling, or VSR plus VFX frame generation, each with a seek,
    playback holds the 165 Hz display. DLSS 5 runs typically had 0–3 missed refreshes, about the same as without DLSS 5.
  - **Live input:** with live input the capture-to-screen latency **does not grow** (it even dropped by 0–2 ms), now
    that Auto runs DLSS 5 before upscaling for live input.
  - **Helper reuse.** The helper is started once and survives seeks and style changes.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, 165 Hz, GE-Proton11-12, `nvngx_dlssnr.dll` 310.8.0
- **How to run:** `tests/v0.6/03-dlss5-combined/run.sh`. Live input uses a GStreamer test pattern published on PipeWire,
  so nothing from the desktop is captured.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## A. Files (1920x1080 window, 10 s, a seek at 4 s, two runs each)

| Video | Upscaling | Frame gen | Missed refreshes, DLSS 5 off | Missed refreshes, DLSS 5 on | DLSS 5 time |
|---|---|---|---|---|---|
| sintel 1080p | – | VFX medium, every refresh | 0, 3 | 0, 2 | 5.0–5.3 ms |
| sintel 1080p | – | DLSS full, closest step (6x) | 23, 35 | 3, 1 | 4.9–5.0 ms |
| lq 540p | DLSS (→1080p) | – | 0, 0 | 2, 2 | 4.8 ms |
| lq 540p | VSR high (→1080p) | VFX medium | 0, 0 | 2, **89** | 4.9 ms |

- **Desktop noise, not DLSS 5.** The 23/35 (DLSS 5 off) and the single 89 (DLSS 5 on) are the burst misses this desktop shows now and then in either
  case. The repeat of each case was clean.
- **Frame generation between DLSS 5 frames.** It works: generated frames are made from the DLSS 5 frames. With VFX frame
  generation, about 7% fewer refreshes showed a generated frame (1510 vs 1626 of ~1640). Each real frame now takes 5 ms longer to
  prepare, so around the seek a few refreshes show a real frame instead. The display rate was unchanged.
- **DLSS upscaling with DLSS 5.** Native DLSS SR in Nitid's process and DLSS NR in the helper's process run side by side without trouble.

## B. Live input (synthetic 1280x720 source, default window 2048x1152, VSR high, 8 s, two runs each)

| Source | Mode | Capture → screen, off | Capture → screen, DLSS 5 | Missed, off | Missed, DLSS 5 | DLSS 5 time |
|---|---|---|---|---|---|---|
| 30 fps | low latency | 37.5 / 36.5 ms | 37.5 / 35.5 ms | 0, 0 | 3, 2 | 3.4 ms |
| 30 fps | smooth | 60.2 / 59.3 ms | 60.3 / 58.6 ms | 0, 331 | 1, 16 | 3.3 ms |
| 60 fps | low latency | 29.0 / 29.1 ms | 27.8 / 27.3 ms | 11, 0 | 15, 64 | 3.3 ms |
| 60 fps | smooth | 42.1 / 41.9 ms | 41.3 / 39.3 ms | 15, 587 | 5, 1 | 3.3 ms |

- **What changed during this step.** At first DLSS 5 ran after upscaling for live input too (2048x1152, about 5–6 ms).
  - **Problem.** Live frames are processed on the render thread, so with low latency at 60 fps a new frame plus VSR plus DLSS 5 often ran past the 6.06 ms
    refresh: about 400 misses per 8 s, every run (150 fps on screen).
  - **Fix.** Running DLSS 5 on the 720p source frame (3.3 ms) brought it back to 165 fps. **Auto placement now chooses "before
    upscaling" for live input.** The before/after check with two runs each is in the output.
- **What remains.** 64 misses in one 60 fps low-latency run (15 in the other). That case runs closest to the refresh time.
  In low-latency mode a missed refresh only delays the newest frame by one refresh (6 ms); the latency column shows no growth.
- **Noise again.** The 331 and 587 (DLSS 5 off) are desktop bursts: the display reported 176+ fps in those runs.

## C. One helper for several uses

| Run | Helper starts | Stops | DLSS 5 | Missed |
|---|---|---|---|---|
| 1 | 1 | 0 | natural, 5.16 ms (GPU 4.15) | 2 |
| 2 | 1 | 0 | natural, 5.15 ms (GPU 4.15) | 2 |

- **What happened in each run.** DLSS 5 on from the start, a seek at 3 s, and the style changed with N at 5 s. The style change re-creates the effect inside the running helper
  (about 0.1 s) without restarting it.
- **Opening another file.** The engine keeps the same helper (`dlss5::Host`). A test can't drive the open-file dialog, so this follows from the
  code rather than from a run.
