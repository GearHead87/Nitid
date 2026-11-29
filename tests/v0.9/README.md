# Nitid 0.9 tests

Tests of 0.9 (Phase 7, part 1: the shared app core, and the Qt Quick spike for `nitid-qt`). One folder per test,
each with `run.sh`, `NOTES.md` and the dated output. Helpers: [../v0.1/common.sh](../v0.1/common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Player logic in a shared library (`apps/core`): does `nitid` behave exactly as 0.8.0? | ✅ | 2026-11-29 | [01-app-core](01-app-core/NOTES.md): `--help` / `--keys` / errors identical; window images bit for bit (video, controls + panels, compare); scripted run with 19 keys, presets, recording, pause, seek: same 106 lines |
| Q1 | Spike: Qt Quick on Nitid's Vulkan device with the engine's texture output: same picture and pacing as `nitid`? | ✅ | 2026-11-29 | [tools/spikes/q1-qt-quick](../../tools/spikes/q1-qt-quick/NOTES.md): picture bit for bit; 165 fps at 165 Hz with / without frame gen, both render loops; resizing clean; swapchain output unchanged (window images bit for bit = 0.8.0 after the presenter refactor) |
