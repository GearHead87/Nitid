# Nitid 0.8 tests

Tests of 0.8 (Phase 5: output and polish: picture adjustments, presets, configurable keys, export / recording with
NVENC, virtual camera). One folder per test, each with `run.sh`, `NOTES.md` and the dated output. Helpers:
[common.sh](common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Picture adjustments: off at defaults, each control right, FXAA on edges, cost? | ✅ | 2026-11-29 | [01-picture](01-picture/NOTES.md): defaults and identity LUT bit for bit; every control moves its statistic the right way; FXAA smooths stepped edges (bug fixed: swapped edge test); contrast is an S-curve (no clipping); everything on: 0.14 ms 1080p, 0.42 ms 4K; generated frames carry it |
| 02 | Presets: save / load / list / delete, --preset = same options, overrides, no regression from the shared options? | ✅ | 2026-11-29 | [02-presets](02-presets/NOTES.md): every setting round-trips; `--preset` gives identical frames to the options; overrides apply on top; release-test jobs identical to 0.7.0; panel section + `nitid-cli presets` (bug fixed: '#' in a LUT file name) |
| 03 | Configurable keys: keys.conf changes, unbinding, mistakes, help shows the keys in use; next-preset? | ✅ | 2026-11-29 | [03-keys](03-keys/NOTES.md): remapped key works and the old one no longer does; moved keys and mistakes give warnings, bad lines change nothing; `nitid --keys`; next-preset cycles presets; help panel lists the keys in use |
| 04 | nitid-cli export (NVENC): picture, sound sync, containers / codecs, speed, errors, release tarball? | ✅ | 2026-11-29 | [04-export](04-export/NOTES.md): 48–53 dB vs lossless; sound offset 0.0 / −0.4 ms, ends with the video; HEVC / H.264 / AV1 in MKV / MP4 / MOV, 0 decode errors; 20x real time 1080p, 5x to 4K, 7.5x with DLSS 5; bundled FFmpeg (r2) has NVENC |
| 05 | Recording in the player (F9 / Rec / --record): picture, sound sync, pause, seek, DLSS 5, live input, cost? | ✅ | 2026-11-29 | [05-recording](05-recording/NOTES.md): 165 fps recordings with frame gen; copied sound +0.0 ms in every case; pause left out, seek ends cleanly; F9 start / stop; live input video only; missed refreshes within noise |
| 06 | Virtual camera (v4l2loopback): what an app reads (format, rate, picture), letterboxing, player / live input, paused, cost, errors? | ✅ | 2026-11-29 | [06-camera](06-camera/NOTES.md): YUYV 1920x1080; 60.0 fps from the player and live input, 24 fps from a file; picture 53–62 dB vs source; keeps sending while paused; 0 missed refreshes; clear errors (bug fixed: 55 → 60 fps pacing) |
