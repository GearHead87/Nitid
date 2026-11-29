# Nitid 0.7 tests

Tests of 0.7: DLSS 5 with several layers, each with its own controls, and screen capture that asks every time. One folder per test,
each with `run.sh`, `NOTES.md` and the dated output. Helpers: [common.sh](common.sh) (the 0.1 helpers, plus where the
DLSS 5 DLL is). NVIDIA's `nvngx_dlssnr.dll` is needed for the DLSS 5 tests and is never committed.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Does screen capture ask which screen or window every time (old saved choice ignored)? | ✅ | 2026-11-29 | [01-capture-asks](01-capture-asks/NOTES.md): dialog every time; old token deleted; no persist_mode / restore_token; W / "Change..." picks another while capturing; dialog withdrawn at quit |
| 02 | DLSS 5 layers: correct, cost, what each control does, flicker, playback? | ✅ | 2026-11-29 | [02-dlss5-layers](02-dlss5-layers/NOTES.md): up to 4 layers in one helper trip; one layer = 0.6.0 bit for bit; strength 0 = off, brightness / colour change split exactly; +4.3 ms and ~400 MB per layer at 1080p (4 layers: 53 fps); tone keeps lighting, structure / skin smooth or add texture (skin unset = follows structure); no flicker; 2 layers + frame gen at 165 Hz, 0–1 missed |
