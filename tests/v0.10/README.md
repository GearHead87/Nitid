# Nitid 0.10 tests

Tests of 0.10 (Phase 7, part 2: `nitid-qt`, the player with a Qt Quick interface). One folder per test, each with
`run.sh`, `NOTES.md` and the dated output. Helpers: [../v0.4/common.sh](../v0.4/common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | nitid-qt against nitid: same text, picture, behaviour, recording, DLSS 5, pacing? | ✅ | 2026-11-30 | [01-nitid-qt](01-nitid-qt/NOTES.md): text and pictures identical (bit for bit), same 106-line scripted run, 165 fps at 165 Hz, recording / live input / DLSS 5 (9.7 ms) the same; fixes: empty start values, choice boxes, layer tabs |
