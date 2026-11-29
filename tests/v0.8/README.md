# Nitid 0.8 tests

Tests of 0.8 (Phase 5: output and polish: picture adjustments, presets, configurable keys, export / recording with
NVENC, virtual camera). One folder per test, each with `run.sh`, `NOTES.md` and the dated output. Helpers:
[common.sh](common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Picture adjustments: off at defaults, each control right, FXAA on edges, cost? | ✅ | 2026-11-29 | [01-picture](01-picture/NOTES.md): defaults and identity LUT bit for bit; every control moves its statistic the right way; FXAA smooths stepped edges (bug fixed: swapped edge test); contrast is an S-curve (no clipping); everything on: 0.14 ms 1080p, 0.42 ms 4K; generated frames carry it |
| 02 | Presets: save / load / list / delete, --preset = same options, overrides, no regression from the shared options? | ✅ | 2026-11-29 | [02-presets](02-presets/NOTES.md): every setting round-trips; `--preset` gives identical frames to the options; overrides apply on top; release-test jobs identical to 0.7.0; panel section + `nitid-cli presets` (bug fixed: '#' in a LUT file name) |
| 03 | Configurable keys: keys.conf changes, unbinding, mistakes, help shows the keys in use; next-preset? | ✅ | 2026-11-29 | [03-keys](03-keys/NOTES.md): remapped key works and the old one no longer does; moved keys and mistakes give warnings, bad lines change nothing; `nitid --keys`; next-preset cycles presets; help panel lists the keys in use |
