# Nitid 0.10 tests

Tests of 0.10 (Phase 7, part 2: `nitid-qt`, the player with a Qt Quick interface). One folder per test, each with
`run.sh`, `NOTES.md` and the dated output. Helpers: [../v0.4/common.sh](../v0.4/common.sh).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | nitid-qt against nitid: same text, picture, behaviour, recording, DLSS 5, pacing? | ✅ | 2026-11-30 | [01-nitid-qt](01-nitid-qt/NOTES.md): text and pictures identical (bit for bit), same 106-line scripted run, 165 fps at 165 Hz, recording / live input / DLSS 5 (9.7 ms) the same; fixes: empty start values, choice boxes, layer tabs |
| 02 | nitid-qt froze after a fullscreen switch; controls lagged behind the mouse: fixed? | ✅ | 2026-11-30 | [02-nitid-qt-fullscreen](02-nitid-qt-fullscreen/NOTES.md): 0.10.0 froze 8 of 8 (GPU fault: Qt sampled the destroyed video image), fixed 0 of 30; controls show edits at once (no stale snapshots) |
| 03 | Virtual camera: does F10 set up its own device (driver loaded / added) through the desktop's password prompt, in nitid and nitid-qt? | ✅ | 2026-11-30 | [03-camera-setup](03-camera-setup/NOTES.md): adds "Nitid Camera" beside OBS's device, or loads the driver; Cancel and quitting while the prompt is open handled; 0 missed refreshes while waiting |
