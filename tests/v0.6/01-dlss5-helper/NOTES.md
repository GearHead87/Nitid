# 0.6 step 1: DLSS 5 in Nitid, through the helper under Proton

- **Result:** ✅ **DLSS 5 works in Nitid.**
  - **Start:** turning it on starts the helper under the newest GE-Proton in 0.6–0.9 s, in the
    background. Playback goes on meanwhile, and the start costs 1–2 missed refreshes.
  - **Cost per real frame:** **4.8 ms at 1080p** and **15.2 ms at 4K**.
  - **Output:** identical across runs.
  - **Missing pieces:** each one is named, and playback goes on without DLSS 5.
  - **Cleanup:** quitting or switching DLSS 5 off leaves no helper processes and no shared files.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, 165 Hz display, GE-Proton11-12 (and Proton 11.0), `nvngx_dlssnr.dll` 310.8.0
- **How to run:** `tests/v0.6/01-dlss5-helper/run.sh`. It needs the DLL, from `nitid-setup-dlss5 <file>` or the S11 copy.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **Settings:**
  - `Settings::enhance` (`Off` / `Dlss5`), `dlss5_style` (default / natural / cinematic) and `dlss5_intensity` (0–1).
  - Command line: `--enhance off|dlss5|dlss5-natural|dlss5-cinematic`, `--enhance-intensity`, `--proton NAME`.
- **Pipeline:** `upscale → enhance (DLSS 5) → frame ring → frame generation`. DLSS 5 runs once per real frame, at the work size,
  so frame generation works between DLSS 5 frames. History is reset at the start, on seeks and on scene cuts.
- **`dlss5::Host` (engine-wide).** It finds the helper (`<libdir>/nitid/dlss5`), the DLL
  (`~/.local/share/nitid/dlss5/nvngx_dlssnr.dll`) and the Protons in Steam (all library folders plus `compatibilitytools.d`).
  - **Proton ranking:** GE-Proton newest first, then Proton x.y newest, then Experimental. One helper is shared by all pipelines, so opening
    another file doesn't restart it.
  - **Frame room:** the helper's room for frames comes in 1080p, 1440p and 4K sizes, so window resizes don't restart it.
- **`dlss5::Client`:**
  - **Start:** starts `proton run nitid-dlss5-helper.exe` on a background thread, in its own process group with its own Proton
    prefix (`~/.cache/nitid/dlss5/prefix/<proton>`), logging to `~/.cache/nitid/dlss5/helper.log`.
  - **Shared file:** deleted as soon as the helper reports ready.
  - **Frames:** go through the shared file with CUDA DMA (S12).
  - **Failure:** if the helper fails or stops answering (3 s), DLSS 5 is reported failed and frames pass through unchanged.
- **Apps:**
  - Keys: **E** (on/off), **N** (style), **[ / ]** (intensity ∓10%).
  - Settings panel: an "Enhance" section with style, intensity (applied on release) and timing.
  - Stats: DLSS 5 time in the window title, stats line and report.
  - `nitid-cli info`: DLSS 5 status and all Protons found.
  - `nitid-cli bench --enhance`: waits for the helper (`Engine::wait_for_effects`) so no frame is left unprocessed.
- **`nitid-setup-dlss5 <file>`:** checks that the file is a Windows DLL with NGX Vulkan functions and DLSS NR, recognises the tested copy by
  its SHA-256 (it warns but still installs unknown copies), and installs it. It downloads nothing: Nitid neither includes nor fetches
  NVIDIA's unreleased DLL.

## Results

### Missing pieces (B)

| Case | `nitid-cli info` says |
|---|---|
| No DLL | `not available: nvngx_dlssnr.dll is not installed (run nitid-setup-dlss5)` |
| Unknown Proton (`NITID_PROTON=Proton-9000`) | `not available: Proton "Proton-9000" not found in Steam` |
| No helper | `not available: the DLSS 5 helper is not part of this build` |

A bench with `--enhance dlss5` but no DLL prints the reason and plays all 48 frames normally.

### Headless (C)

- **Helper start:** 0.9 s cold (empty cache, so Proton creates a new prefix) and 0.6 s warm. Proton 11.0 also took 0.6 s.

| Size | DLSS 5 | Throughput | DLSS 5 round trip | DLSS 5 on the GPU |
|---|---|---|---|---|
| 1920x1080 (no upscaling) | off | 2835 fps | – | – |
| 1920x1080 (no upscaling) | on | **207 fps** | **4.75 ms** | 3.90 ms |
| 3840x2160 (VSR high) | off | 356 fps | – | – |
| 3840x2160 (VSR high) | on | **55 fps** | **15.22 ms** | 12.64 ms |

- **Overhead.** Round trip minus DLSS 5's own GPU time is 0.85 ms at 1080p and 2.6 ms at 4K, as in S12.
- **Determinism.** Two DLSS 5 runs gave identical output (framemd5 hash `90e02bb0fbd0`). PSNR against DLSS 5 off is 32.2 dB, about as much change as in S11.
- **4K.** About 55 real frames per second, enough for 24, 30 and 50 fps video. 60 fps video at 4K would fall behind; frames are then
  skipped, as with any slow effect.

### Window playback (D): sintel 1080p in a 1920x1080 window, 8 s per run

| Run | DLSS 5 | Missed refreshes | Helper ready | DLSS 5 time |
|---|---|---|---|---|
| 1 | off | 117 | – | – |
| 2 | on | 1 | 673 ms | 4.85 ms (GPU 3.98) |
| 3 | off | 0 | – | – |
| 4 | on | 2 | 663 ms | 4.89 ms (GPU 4.01) |
| 5 | off | 0 | – | – |
| 6 | on | 1 | 683 ms | 4.95 ms (GPU 4.08) |

- **The 117 in run 1 was with DLSS 5 off.** This desktop sometimes reports bursts of misses (see the 0.5 notes). With DLSS 5 on,
  runs had 1–2 misses each, all in the second the helper starts. Per-second stats in an earlier try showed them at the start only.
- **Toggling.** Turning DLSS 5 on with E at 2 s and off at 5 s gave one helper start, one stop and 2 missed refreshes.
- **Cleanup.** After each run: 0 helper processes and 0 `/dev/shm/nitid-dlss5-*` files.

## Not yet tested (step 2 and later)

- **Picture.** How DLSS 5 looks on real video across shots, how much it flickers, and the style and intensity settings in playback.
- **Placement.** Running it before upscaling (cheaper at 4K: 1080p source = 4.8 ms instead of 15 ms) vs after (the current choice).
- **Together with:** frame generation (VFX, DLSS), DLSS upscaling, and screen capture.
