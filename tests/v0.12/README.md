# Nitid 0.12 tests

Tests of 0.12 (playback speed; 0.12.1: the AUR packages; 0.12.2: where the NVIDIA runtimes are found). One folder per test, each with `run.sh`, `NOTES.md` and the dated output.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Playback speed 0.25x .. 4x in nitid and nitid-qt: clock, A/V sync, pitch, keys, slow motion, subtitles, seek, recording? | ✅ | 2026-12-01 | [01-speed](01-speed/NOTES.md): position = speed x time (within 0.1 s), A/V within 0.4 ms, 440 Hz stays 440 Hz at every speed, 165 fps and 0 missed refreshes, slow motion filled by frame generation |
| 02 | AUR packages (`nitid` split into libnitid / nitid / nitid-qt / nitid-cli, `nitid-bin`, `nitid-vfx-runtime`, `nitid-dlss-runtime`): build, clean install, play from the packaged files? | ✅ | 2026-12-01 | [02-aur-packages](02-aur-packages/NOTES.md): all four build and install into a clean Arch Linux; exports with VSR + VFX frame gen and DLSS + DLSS frame gen and both players work from the packaged files |
| 03 | Where Nitid finds NVIDIA's runtimes (app menu, per-user copy, variables, a fresh PC), and what it says when one is missing? | ✅ | 2026-12-02 | [03-runtime-messages](03-runtime-messages/NOTES.md): `info` shows each runtime's folder and why; missing ones name the AUR package and setup script and list the folders searched; `NITID_VFX_DIR` = only that folder; the AUR packages depend on `nitid-dlss-runtime` |
