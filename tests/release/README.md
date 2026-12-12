# Release tests

Tests of the release build on a machine with an NVIDIA RTX GPU. GitHub Actions runners have no GPU, so CI
checks only that the tarball builds, passes the unit tests and the dependency check, and starts on Ubuntu,
Debian, Fedora and Arch. These tests check that it really works. Run them before tagging a release
([docs/releasing.md](../../docs/releasing.md)). One folder per test, each with `run.sh`, `NOTES.md` and the
dated output.

| Test | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Linux tarball (built in Docker like CI): runs on this machine like a user would use it? | ✅ | 2026-11-26 | [01-linux-tarball](01-linux-tarball/NOTES.md): nitid-setup-vfx installs the runtime; 165 fps, 0 missed refreshes (540p, 1080p, 4K AV1); output identical to the developer build |
| 01 | 0.2.0 tarball: sound, seeking, FSR / NIS, on-screen controls | ✅ | 2026-11-26 | [01-linux-tarball](01-linux-tarball/NOTES.md#020-2026-11-26): A/V +2.3 ms, seek 46 ms, identical frames to the developer build (VSR + FG, FSR + seek) |
| 01 | 0.3.0 tarball: render-ahead (frame gen HIGH), compare view, clean-up | ✅ | 2026-11-26 | [01-linux-tarball](01-linux-tarball/NOTES.md#030-2026-11-26): HIGH at stride 2, 165 fps; A/V −0.7 ms; identical frames to the developer build |
| 01 | 0.4.0 tarball: live input (PipeWire), video, frame gen HIGH | ✅ | 2026-11-27 | [01-linux-tarball](01-linux-tarball/NOTES.md#040-2026-11-27): live 60 → 165 fps, 29 ms capture → screen; identical frames to the developer build |
| 01 | 0.9.0 tarball: shared app core, engine texture output; everything as 0.8.0? | ✅ | 2026-11-29 | [01-linux-tarball](01-linux-tarball/NOTES.md#090-2026-11-29): every player row as 0.8.0 (recording 984 frames with sound, DLSS 5 one and two layers); identical frames to the developer build in all six jobs; a first run was changed by desktop key presses (kept as run1) |
| 01 | 0.10.0 tarball: nitid-qt with bundled Qt; everything else as 0.9.0? | ✅ | 2026-11-30 | [01-linux-tarball](01-linux-tarball/NOTES.md#0100-2026-11-30): nitid-qt from the tarball plays at 165 fps, sound in sync, DLSS 5 + recording, picture bit for bit = nitid, no Qt warnings; found and fixed: its embedded QML module wasn't found outside the build tree |
| 01 | 0.10.1 tarball: nitid-qt fixes; everything else as 0.10.0? | ✅ | 2026-11-30 | [01-linux-tarball](01-linux-tarball/NOTES.md#0101-2026-11-30): same 14 frame hashes as 0.10.0, nitid-qt picture bit for bit = nitid, DLSS 5 + recording, no Qt warnings; fullscreen 0 of 15 froze |
| 01 | 0.10.2 tarball: virtual camera setup through the desktop's password prompt; everything else as 0.10.1? | ✅ | 2026-11-30 | [01-linux-tarball](01-linux-tarball/NOTES.md#0102-2026-11-30): same 14 frame hashes, camera row 144 frames, nitid adds its device after the password and nitid-qt handles Cancel from the tarball |
| 01 | 0.11.0 tarball: subtitles, bundled libass; everything else as 0.10.2? | ✅ | 2026-11-30 | [01-linux-tarball](01-linux-tarball/NOTES.md#0110-2026-11-30): same 14 frame hashes, subtitles bit for bit = developer build (bundled libass), export burns them in, 165 fps |
| 01 | 0.12.0 tarball: playback speed, bundled SoundTouch; everything else as 0.11.0? | ✅ | 2026-12-01 | [01-linux-tarball](01-linux-tarball/NOTES.md#0120-2026-12-01): same 14 frame hashes, subtitles bit for bit, nitid-qt = nitid; missed-refresh bursts in two rows are desktop noise (0.11.0 shows the same, interleaved runs) |
| 01 | 0.14.0 tarball: desktop media controls, nitid-qt while minimized, the user guide; everything else as 0.13.0? | ✅ | 2026-12-12 | [01-linux-tarball](01-linux-tarball/NOTES.md#0140-2026-12-12): identical frames to the developer build in all six jobs and the export; the 0.13 and 0.14 tests pass on the tarball; three slow rows from desktop use, normal when rerun interleaved with 0.13.0 |
