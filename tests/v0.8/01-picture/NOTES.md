# 0.8 step 1: Picture adjustments (sharpening, anti-aliasing, colour, 3D LUT)

- **Result:** ✅ **A new "Picture" stage runs after upscaling and DLSS 5, before frame generation.**
  - **Defaults:** off at their defaults, bit for bit.
  - **Controls:** each one does what it says.
  - **Cost:** everything at once costs 0.14 ms per 1080p frame and 0.42 ms at 4K.
  - **Frame generation:** generated frames carry the adjustments.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080
- **How to run:** `tests/v0.8/01-picture/run.sh` (with [stats.py](stats.py); the LUTs are generated)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **`Settings::adjust` (`nitid::Adjust`):**
  - anti-aliasing (off / FXAA)
  - sharpen (0–100%)
  - brightness (±50%)
  - contrast (0–200%, an S-curve)
  - saturation (0–200%)
  - gamma (0.2–5)
  - temperature (cool ↔ warm)
  - a `.cube` 3D LUT file with a strength
- **Order:** FXAA → sharpening → colour (temperature, contrast, brightness, saturation, gamma) → LUT.
- **Kernels:** Nitid's own CUDA kernels ([adjust.cu](../../../libnitid/src/gpu/kernels/adjust.cu)): FXAA written for Nitid after the published FXAA 3.11 algorithm,
  colour grading, and a trilinear 3D LUT. Sharpening reuses FSR 1's RCAS from `scale.cu`. A `.cube` reader is in
  [cube_lut.cpp](../../../libnitid/src/core/cube_lut.cpp), with unit tests.
- **Cheap changes:** changing only the picture adjustments doesn't reconfigure anything else, so the sliders apply while dragging
  without restarting VSR, DLSS or DLSS 5's history.
- **Apps:**
  - **Settings panel:** a "Picture" section with sliders (right-click resets one), "Load LUT..." (a file dialog for .cube files), "Reset picture", and the time per frame.
  - **Command line:** `--adjust SPEC` and `--lut FILE` (player and `nitid-cli bench`), e.g.
    `--adjust aa=fxaa,sharpen=0.3,contrast=1.1`. `adjust_spec()` / `parse_adjust()` are for the presets.
  - **Stats:** the window title, stats line and report show the picture stage.

## A. Defaults

| Case | Result |
|---|---|
| `--adjust default` | identical to no adjustments |
| identity LUT (33³) | identical (PSNR ∞) |

## B. What each control does (sintel desert shot at 38.5 s; stats.py)

| Setting | mean luma | contrast (luma SD) | saturation | warmth (R−B) | detail |
|---|---|---|---|---|---|
| none | 0.452 | 0.268 | 0.308 | +0.216 | 0.0060 |
| brightness +0.1 / −0.1 | 0.554 / 0.378 | | | | |
| contrast 130% / 70% | | 0.280 / 0.253 | | | |
| saturation 150% / 0 | | | 0.419 / 0.000 | | |
| gamma 1.5 / 0.7 | 0.534 / 0.368 | | | | |
| temperature +0.5 / −0.5 | | | | +0.278 / +0.153 | |
| sharpen 50% / 100% | | | | | 0.0077 / 0.0195 |
| FXAA | | | | | 0.0057 (slightly softer) |
| test LUT (R ×1.08, B ×0.88) / at 50% | | | | +0.314 / +0.265 | |

- **Contrast.** It is an S-curve through black, mid-grey and white.
  - **The first version** used a straight line around mid-grey. On the dark face close-up (mean luma 0.06) "more contrast" clipped the shadows to black,
    and the frame's spread went *down*.
  - **The S-curve** never clips. On a dark frame it still darkens the darks, which is what more contrast means.
  - **Test frame.** The control table therefore uses a mid-tone shot.

## C. FXAA on an aliased edge

A synthetic black / white edge with a slope of 0.1 (10-pixel steps), 1920x1080.

| | In-between pixels |
|---|---|
| off | 0 |
| FXAA | 0.167% of the frame (≈ 1.8 pixels along the whole edge) |

![fxaa](fxaa-edge.png)

- **Bug found and fixed.** The first version swapped the horizontal and vertical edge tests, so long horizontal steps were treated as vertical edges
  (only 0.018% changed). After the fix the steps become a smooth gradient (crop: off | FXAA, 4x).
- **SMAA:** not done. FXAA covers anti-aliasing for video and screen capture.

## D. Cost (240 frames)

| Size | Everything on (FXAA, sharpen 40%, colour, 33³ LUT) |
|---|---|
| 1080p | 0.14 ms per source frame (2775 → 2531 fps headless) |
| 4K (after VSR high) | 0.42 ms (354 → 308 fps) |

- **With frame generation:** with VFX frame generation 2x and saturation 0, generated frames are grey as well (saturation 0.000). They are made from the adjusted frames.

## E. Crops (Nitid's output, 38.5 s)

none · contrast 130% · saturation 150% · temperature +50% · sharpen 100% · warm test LUT

![picture](picture-38.5.jpg)

- **Panel check.** The panel was checked in Nitid's own window image (`--capture-at`): the Picture section, the LUT name, Clear, strength and the time render.
