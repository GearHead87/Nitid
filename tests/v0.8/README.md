# Nitid 0.8 tests

Tests of 0.8 (Phase 5: output and polish: picture adjustments, presets, configurable keys, export / recording with
NVENC, virtual camera). One folder per test, each with `run.sh`, `NOTES.md` and the dated output. Helpers:
[common.sh](common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Picture adjustments: off at defaults, each control right, FXAA on edges, cost? | ✅ | 2026-11-29 | [01-picture](01-picture/NOTES.md): defaults and identity LUT bit for bit; every control moves its statistic the right way; FXAA smooths stepped edges (bug fixed: swapped edge test); contrast is an S-curve (no clipping); everything on: 0.14 ms 1080p, 0.42 ms 4K; generated frames carry it |
