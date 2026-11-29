# Nitid 0.6 tests

Tests of 0.6 (DLSS 5: DLSS Neural Rendering through a Windows helper under Proton; spikes S10–S12). One folder per test,
each with `run.sh`, `NOTES.md` and the dated output. Helpers: [common.sh](common.sh) (the 0.1 helpers, plus where the
DLL is). NVIDIA's `nvngx_dlssnr.dll` is needed and never committed (`nitid-setup-dlss5 <file>`).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | DLSS 5 in Nitid: helper starts, frames go through, cost, missing pieces, cleanup? | ✅ | 2026-11-29 | [01-dlss5-helper](01-dlss5-helper/NOTES.md): ready in 0.6–0.9 s (background); 4.8 ms per 1080p frame, 15.2 ms at 4K; output deterministic; missing DLL / Proton / helper reported; 1–2 missed refreshes at start; no leftovers |
| 02 | What DLSS 5 does to real video (styles, intensity, flicker), before or after upscaling? | ✅ | 2026-11-29 | [02-dlss5-picture](02-dlss5-picture/NOTES.md): clear re-render (skin, neutral grade); styles differ, 50% ≈ halfway; no flicker (frames +5.5 dB steadier), no ghosting; before upscaling 2.4x cheaper at 4K, looks close → Auto placement |
| 03 | DLSS 5 with frame gen (VFX, DLSS 6x), DLSS / VSR upscaling, seeks, live input? | ✅ | 2026-11-29 | [03-dlss5-combined](03-dlss5-combined/NOTES.md): all combinations hold 165 Hz (0–3 missed typical); live latency unchanged once Auto runs DLSS 5 before upscaling for live input (was ~400 misses at 60 fps low latency); one helper across seeks / style changes |
