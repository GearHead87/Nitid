# Nitid 0.14 tests

Tests of 0.14 (the desktop's media controls; 0.14.1: a message box when a player can't start). One folder per test, each with `run.sh`, `NOTES.md` and the dated
output. Test media and the tone finder come from [tests/v0.13](../v0.13/README.md) (`make-media.sh`, `tones.py`).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | The desktop's media controls (MPRIS): found, shows the right things, every request, signals, minimized, quit, `--no-mpris`? | ✅ | 2026-12-12 | [01-mpris](01-mpris/NOTES.md): both players; every request works and the signals come; found: nitid-qt stopped while minimized (fixed in step 2) |
| 02 | Playing on while the window is minimized? | ✅ | 2026-12-12 | [02-minimized](02-minimized/NOTES.md): both players go on with sound and stay in sync; 0.13.0's nitid-qt froze and went silent; fix: nitid-qt renders with its own thread while Qt doesn't draw |
| 03 | A message box when a player can't start (or the GPU fails) and there's no terminal; none from a terminal, on a normal start or for a missing file? | ✅ | 2026-12-15 | [03-error-popup](03-error-popup/NOTES.md): both players, no Vulkan driver and no CUDA device: the reason and the fix in short lines; 0.14.1 |
