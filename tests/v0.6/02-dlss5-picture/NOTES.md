# 0.6 step 2: What DLSS 5 does to real video, and where it should run

- **Result:** ✅
  - **Look.** DLSS 5 visibly re-renders the picture: more natural skin with pores and freckles, a more neutral colour grade, and
    more surface detail on walls and sand. The three styles differ clearly, and 50% intensity is about halfway.
  - **No flicker or ghosting.** Frames change *less* from one to the next than without DLSS 5, and fast motion shows no trails.
  - **Placement.** Running it **before upscaling is 2.4x cheaper at 4K** (131 vs 55 fps) and looks close (39.5 dB apart).
  - **New setting.** `Dlss5Placement` (Auto / Before / After). Auto runs DLSS 5 after upscaling up to 1440p and before it above that.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, GE-Proton11-12, `nvngx_dlssnr.dll` 310.8.0
- **How to run:** `tests/v0.6/02-dlss5-picture/run.sh`
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## A. Looks

Nitid's own window images (`--capture-at`): sintel 1080p in a 1920x1080 window, no upscaling, no frame generation. Each crop
shows, left to right: **off · default · natural · cinematic · default at 50%**.

| Moment | PSNR against off: default / natural / cinematic / 50% |
|---|---|
| 14.5 s face close-up | 30.3 / 30.7 / 30.3 / 36.2 dB |
| 20 s alley, running | 28.1 / 25.2 / 26.3 / 34.0 dB |
| 32 s face, dark | 34.5 / 33.6 / 31.3 / 40.4 dB |
| 38 s desert | 31.7 / 22.8 / 25.8 / 37.6 dB |

Lower PSNR means a bigger change. It measures how much DLSS 5 changes the picture, not whether the result looks better.

![14.5 s](look-14.5.jpg)
![20 s](look-20.jpg)
![32 s](look-32.jpg)
![38 s](look-38.jpg)

- **Default.** The warm orange grade becomes neutral; skin gets real texture (pores, freckles); hair and stone get finer.
- **Natural.** The strongest change on scenery: the desert and the alley shift colour and contrast the most (22.8 and 25.2 dB).
- **Cinematic.** Warmer and more contrasty than default. Its frames change the least from one to the next (see B).
- **50%.** About halfway between off and default in every shot (PSNR about 6 dB higher than default).
- **Judging.** Which look is better is a matter of taste. **The user should judge these crops**; no number can say.

## B. Flicker

96 lossless frames from 0:14: a face close-up, then a cut and a slow shot. The table gives the mean PSNR between each frame and the next.

| | off | default | natural | cinematic |
|---|---|---|---|---|
| Consecutive-frame PSNR | 35.30 dB | **40.75 dB** | 40.84 dB | 43.32 dB |

- **What it means.** With DLSS 5, frames differ *less* from one to the next (about 5.5 dB more similar). DLSS 5 smooths the film grain and noise
  that make each source frame slightly different, so it adds no flicker.
- **Ghosting check.** Less change could also mean ghosting, since DLSS 5 gets zero motion vectors here. The fast shot at 0:26 (dragon and
  bird, [motion-26s.jpg](motion-26s.jpg), off | DLSS 5) and the running figure at 20 s show no trails: moving parts blur
  the same with and without it.
- **Decision.** No motion vectors are sent to DLSS 5. Optical flow would cost about 1 ms plus an 8 MB transfer per frame, with nothing to fix.

![fast motion](motion-26s.jpg)

## C. Before or after upscaling

Sintel 1080p upscaled to 3840x2160 with VSR high, 240 frames.

| DLSS 5 runs | Throughput | DLSS 5 round trip | DLSS 5 on the GPU |
|---|---|---|---|
| after upscaling (on 4K) | 55 fps | 15.26 ms | 12.68 ms |
| before upscaling (on 1080p) | **131 fps** | **4.77 ms** | 3.93 ms |
| auto (picks before at 4K) | 132 fps | 4.75 ms | 3.93 ms |
| auto at 2560x1440 output (picks after) | 100 fps | 7.14 ms | 5.86 ms |

- **How close the two placements are.** After vs before is 39.5 dB apart. After vs off is 32.9 dB, and before vs off is 31.3 dB.
- **What differs.** Crops (off · after · before, frame at 14.5 s): after has slightly finer pore detail, while before is a little softer, since
  VSR upscales what DLSS 5 drew at 1080p. The look (colour, skin, light) is the same.

![placement](place-4k.jpg)

- **Decision.** New setting `Settings::dlss5_placement` (`--enhance-at auto|before|after`, and "Runs" in the settings panel).
  - **Auto:** after upscaling when the upscaled frame is at most 2560x1440 pixels (≤ 7 ms), before upscaling above that.
  - **4K.** Auto keeps DLSS 5 real-time up to 60 fps video: 4.8 ms instead of 15 ms per frame.
  - **Stats.** The stats show "(before upscaling)" when it runs there.
