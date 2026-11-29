# 0.7 step 2: DLSS 5 layers and per-layer controls

- **Result:** ✅ **DLSS 5 now stacks up to 4 layers, each with its own controls.** Each layer runs on the previous layer's result.
  - **One default layer:** gives the 0.6.0 output bit for bit.
  - **The mix controls:** do exactly what they say.
  - **Cost of extra layers:** each extra layer costs its own GPU time (about 4.3 ms at 1080p) and about 400 MB of GPU memory. Every frame still makes one trip to the helper and back.
  - **Playback:** two layers with frame generation play at the display refresh, with 0–1 missed refreshes.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, 165 Hz, GE-Proton11-12, `nvngx_dlssnr.dll` 310.8.0
- **How to run:** `tests/v0.7/02-dlss5-layers/run.sh` (needs the DLL)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **Layers in the helper.** The helper keeps one DLSS NR effect per layer (NGX feature 18; several at once work, as Veyra's probe found on Windows).
  - **Order of work.** It runs the layers one after another on the GPU, with a small Vulkan compute shader ([mix.comp](../../../libnitid/dlss5-helper/mix.comp), SPIR-V committed as `mix.spv.inc`) after each one.
  - **One trip per frame.** One upload, all layers, one download.
  - **Protocol.** Version 2 (`NitidDlss5Layer`, per-layer GPU times).
- **Per-layer settings** (`nitid::Dlss5Layer`, `Settings::dlss5_layers` and `dlss5_layer_count`, up to `kMaxDlss5Layers` = 4):
  - **Model settings.** Read when the layer's effect is created; changing one re-creates only that layer's effect, about 0.1 s.
    - style
    - intensity (0–1)
    - local tone (0–1)
    - local structure (0–1)
    - skin (0–2, or "same as structure", the default)
  - **Mix settings.** Applied every frame: `input + strength × (brightness × Δluma + colour × Δcolour)`.
    - strength (0–200%)
    - brightness change (0–200%)
    - colour change (0–200%)
  - **On / off per layer.** A layer that is off is skipped. When it comes back, its history starts over.
- **Apps:**
  - **Player settings panel:** layer tabs with "+", On, Copy, Reset and Remove. Style, Intensity, then "Model details" and "Mix".
    The status line shows the GPU time per layer.
  - **Keys:** N and [ ] act on the first layer.
  - **Command line:** `--enhance-layer SPEC`, repeated for each layer, in both `nitid` and `nitid-cli bench`. For example:
    `--enhance-layer style=natural,intensity=0.8 --enhance-layer style=cinematic,strength=0.5,colour=0`.
    `dlss5_layer_spec()` / `parse_dlss5_layer()` write and read the same text, for the presets in 0.8.
  - **Bench:** a per-layer GPU time row.

## A. Correctness (48 lossless frames, sintel 1080p from 0:14)

| Case | Result |
|---|---|
| one default layer | hash `90e02bb0fbd0`: **identical to 0.6.0** (and the release-test run, `377f50d1`, too) |
| default + a skipped layer | identical to one layer |
| strength 0 | identical to DLSS 5 off |
| brightness change 0 | brightness (Y) 59 dB from off, colour as with DLSS 5 (U/V 42.5 / 40.5, same as one layer) |
| colour change 0 | colour (U/V) 52.5 / 62.9 dB from off, brightness as with DLSS 5 (Y 33.4) |
| two layers, two runs | identical |

- **Bug found and fixed.** A skipped layer made the helper hang. Its GPU timestamps were never written, and reading the results waits for every query in the range.
  Skipped layers now write an empty pair of timestamps.

## B. Cost (240 frames)

| Layers | Size | Throughput | Round trip | GPU per layer | GPU memory (Nitid + helper) |
|---|---|---|---|---|---|
| 1 | 1080p | 194 fps | 5.05 ms | 4.18 ms | +1.06 GB |
| 2 | 1080p | 104 fps | 9.51 ms | 4.18, 4.32 ms | +1.45 GB |
| 3 | 1080p | 70 fps | 14.1 ms | 4.2–4.4 ms | +1.86 GB |
| 4 | 1080p | 53 fps | 18.7 ms | 4.2–4.4 ms | +2.23 GB |
| 2, after upscaling | 4K (VSR high) | 29 fps | 31.2 ms | 14.0, 14.2 ms | +3.3 GB |
| 2, before upscaling | 4K (VSR high) | 79 fps | 9.6 ms | 4.2, 4.4 ms | +2.0 GB |

- **What a layer costs.** Each further layer adds its GPU time; the mix shader adds about 0.15 ms of that. The transfer is paid once.
- **Real-time limits:**
  - **1080p:** four layers manage 53 real frames per second, enough for 24–50 fps video.
  - **4K:** two layers after upscaling (29 fps) are only enough for 24 fps video. Auto runs DLSS 5 before upscaling at 4K, which gives 79 fps.

## C. What the controls do (one layer, 48 frames; PSNR in dB, Y / U / V; lower = more change)

| Setting | vs off | vs one default layer | What it does (crops) |
|---|---|---|---|
| tone 0 | 39.0 / 47.4 / 47.2 | 35.4 / 42.0 / 40.7 | keeps the original lighting (the warm light stays); detail is still re-rendered |
| tone 0.5 | 36.6 / 46.8 / 44.9 | 40.7 / 47.0 / 46.0 | halfway |
| structure 0 | 35.2 / 42.8 / 41.0 | 38.8 / 48.8 / 47.8 | smoother skin, less added texture (skin follows) |
| skin 0 | 34.3 / 42.2 / 40.6 | 40.2 / 50.8 / 50.2 | smoother skin only |
| skin 1 | 33.3 / 42.5 / 40.5 | identical | = the default while structure is 1 |
| skin 2 | 33.4 / 43.0 / 40.8 | 49.4 / 53.9 / 54.8 | a little more skin texture |
| intensity 50% | 39.3 / 47.9 / 46.2 | 39.1 / 47.6 / 46.2 | about halfway (the model's own blend) |
| strength 50% | 38.9 / 47.9 / 46.2 | 39.5 / 47.7 / 46.3 | about halfway (Nitid's mix); close to intensity 50% |
| brightness change 0 | 59.0 / 42.5 / 40.5 | 33.3 / 70.8 / 72.4 | DLSS 5's colours on the original brightness |
| colour change 0 | 33.4 / 52.5 / 62.9 | 54.0 / 43.4 / 40.7 | DLSS 5's shading and detail with the original (warm) colours |
| colour change 200% | 33.4 / 36.5 / 34.6 | 54.9 / 42.1 / 40.5 | twice DLSS 5's colour shift |
| two layers default + default | 29.4 / 38.6 / 36.2 | 37.3 / 45.9 / 43.6 | further in the same direction: more neutral, more pore detail |
| two layers default + cinematic | 29.0 / 38.8 / 36.6 | 35.0 / 45.7 / 43.7 | more contrast |

- **What "skin unset" means.** The DLL's "unset" skin value follows local structure: structure 0 with skin unset gave the same output as structure 0, skin 0, to six decimals.
  So the default is now called "Skin: same as structure".
- **Crops.** Nitid's own output, frame at 14.5 s. **The user should judge these**; the numbers only say how much changes.
  - [layers-14.5.jpg](layers-14.5.jpg): off · one layer · default + default · default + cinematic
  - [model-14.5.jpg](model-14.5.jpg): one layer · tone 0 · structure 0 · skin 0 · skin 2
  - [mix-14.5.jpg](mix-14.5.jpg): one layer · strength 50% · brightness change 0 · colour change 0 · colour change 200%

![layers](layers-14.5.jpg)
![model](model-14.5.jpg)
![mix](mix-14.5.jpg)

## D. Flicker (96 frames, mean PSNR between consecutive frames)

| off | one layer | default + default | default + cinematic |
|---|---|---|---|
| 35.30 dB | 40.75 dB | 40.35 dB | 41.86 dB |

- **No flicker added.** Stacked layers stay as steady as one layer.

## E. Window playback (1920x1080 window, VFX frame gen medium at 165 Hz, 10 s, seek at 4 s, two runs)

| Layers | Missed refreshes | DLSS 5 time |
|---|---|---|
| 1 | 1, 0 | 4.9–5.0 ms |
| 2 (default + cinematic) | 1, 1 | 9.3–9.4 ms |

- **With frame generation.** Generated frames fill the screen between the DLSS 5 frames. With two layers, about 1215 instead of 1420 of about 1637 refreshes show a generated frame,
  because each real frame takes about 9 ms longer to prepare. The display rate is unchanged.
- **Panel check.** The settings panel was checked in Nitid's own window image (`--capture-at`, two layers): tabs, controls and per-layer times render.

## F. The helper never outlives Nitid

- **Found in the release test.** A helper from the developer build was still running 16 minutes after its Nitid had gone, with its main thread busy in user mode.
  The exact trigger did not come back in a dozen runs (bench, player, settings panel, quitting).
  - **Likely cause:** a blocking read of GPU timestamps (`VK_QUERY_RESULT_WAIT_BIT`, which the driver spins on) for a query that a failed layer never wrote.
  - **Why it stayed:** Nitid's stop only signalled Proton's process group, and the helper is not in it.
- **Fixes:**
  - **Timestamps:** the helper reads only the timestamp pairs that were written, without waiting (the frame's fence has already been waited for).
  - **Watchdog thread:** every 0.5 s it ends the helper if Nitid's process is gone, or if quitting takes more than 5 s, whatever the
    main thread is doing.
  - **Nitid's stop:** it now also ends the helper by the Linux pid the helper reports.

| Nitid ended by | Helper (and Proton) processes while playing | 0.5 s after | 2 s after |
|---|---|---|---|
| SIGKILL | 3 | 0 | 0 |
| SIGTERM | 3 | 0 | 0 |

(The command-line match counts the helper, Proton's launcher and Wine's loader for it.)
