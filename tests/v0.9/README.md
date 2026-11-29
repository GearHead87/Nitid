# Nitid 0.9 tests

Tests of 0.9 (Phase 7, part 1: the shared app core, and the Qt Quick spike for `nitid-qt`). One folder per test,
each with `run.sh`, `NOTES.md` and the dated output. Helpers: [../v0.1/common.sh](../v0.1/common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Player logic in a shared library (`apps/core`): does `nitid` behave exactly as 0.8.0? | ✅ | 2026-11-29 | [01-app-core](01-app-core/NOTES.md): `--help` / `--keys` / errors identical; window images bit for bit (video, controls + panels, compare); scripted run with 19 keys, presets, recording, pause, seek: same 106 lines |
