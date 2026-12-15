# Release test 01: Linux tarball

**Question:** does the release tarball, built in Docker on Ubuntu 24.04 the same way GitHub Actions builds it,
work on a real machine the way a user would use it?

**Machine:** Arch (CachyOS), RTX 5080, driver 620.73.04, 165 Hz display.
**Run:** `tests/release/01-linux-tarball/run.sh` (add `--no-build` to reuse `out/`). Output:
[output-2026-11-26.md](output-2026-11-26.md).

## Result: ✅

| Check | Result |
|---|---|
| Build in Docker (`packaging/linux/docker-build.sh`) | Unit tests pass, dependency check passes, both programs start. Tarball 12 MB |
| Host libraries needed | glibc (newest symbol GLIBC_2.38), libstdc++ (GLIBCXX_3.4.32 = GCC 13), libgcc_s, zlib, libvulkan.so.1, libcuda.so.1. Everything else is bundled |
| Before the VFX runtime | `nitid-cli info` reports "VFX runtime not installed (run nitid-setup-vfx...)" and the hint; video still plays without AI effects |
| `nitid-setup-vfx --yes` | Downloads NVIDIA's wheel (443 MB), checks the SHA-256, unpacks 578 MB of libraries. Second run: "already installed". `--uninstall` removes it |
| After | Runtime 1.3.0.0 found automatically in `$XDG_DATA_HOME/nitid/vfx/nvvfx/libs`; upscaling and frame gen available |
| Bundled FFmpeg 9.1 | 4K AV1 decoded with NVDEC + GPU colour conversion |
| Window playback (VSR HIGH + FG MEDIUM per refresh, 6 s each) | 540p, 4K AV1 and the 1080p Sintel trailer: 165.0 fps measured, 0 missed refreshes, 0 skipped |
| Same output as the developer build | `nitid-cli bench` 540p → 1080p, VSR + FG 2x, 96 frames, lossless: **identical frames** (same framemd5, PSNR inf) |

**Tarball built by GitHub Actions** (release dry run 45791817755, 2026-11-26), on the same machine: checksum OK,
VFX effects available, Sintel trailer for 5 s with VSR + FG MEDIUM per refresh: 165.0 fps, 0 skipped,
1 missed refresh out of 786 frames. That is start-up jitter; the local runs had 0.

## 0.2.0 (2026-11-26)

Same test with the 0.2 additions ([output-2026-11-26-v0.2.0.md](output-2026-11-26-v0.2.0.md)): tarball 12 MB,
dependency check passes (PipeWire is loaded at run time, so it is not a link dependency). On the GPU: sound
through PipeWire in sync (A/V +2.3 ms, Bluetooth headphones 225 ms), seek to 30 s in 46 ms, FSR 1 0.15 ms, the
open-file screen runs, 165 fps. Release vs developer build: **identical frames** for VSR + frame gen 2x and for
FSR 1 after a seek. (lq_540p had 26 missed refreshes in its single 6 s run; the others 0.)

## 0.3.0 (2026-11-26)

[output-2026-11-26-v0.3.0.md](output-2026-11-26-v0.3.0.md): tarball 12 MB, checks pass. On the GPU: frame gen
HIGH + compare view with render-ahead pacing (one frame every 2 refreshes, 165 fps, 2 missed refreshes in 8 s),
sound in sync (A/V −0.7 ms), seek + FSR 1, open screen. Release vs developer build: identical frames (the same
checksums as 0.2.0: the headless pipeline did not change).

## 0.4.0 (2026-11-27)

[output-2026-11-27-v0.4.0.md](output-2026-11-27-v0.4.0.md): tarball 12 MB, checks pass (libdbus and PipeWire are
loaded at run time, so still no new link dependencies). On the GPU: live input from a synthetic PipeWire source
(60 fps in, 165 fps out, 29 ms capture → screen), video playback, frame gen HIGH pacing, compare, seek + FSR 1.
Release vs developer build: identical frames. (Desktop screen capture is test v0.4/02; not repeated here.)

## 0.5.0 (2026-11-28)

[output-2026-11-28-v0.5.0.md](output-2026-11-28-v0.5.0.md): tarball 12 MB; the build now fetches the pinned DLSS SDK
(headers + `libnvsdk_ngx.a`, SHA-256 checked) and ships the DLSS module `lib/libnitid-dlss.so`, `bin/nitid-setup-dlss`
and NVIDIA's RTX SDKs license; dependency check and smoke test pass (the module needs only libvulkan / libstdc++ /
libc). From the tarball: `nitid-setup-dlss` installs 64 MB; `nitid-cli info` reports DLSS 310.9.16 (SR, FG up to 6x)
and optical flow; DLSS upscaling + DLSS frame generation 6x per refresh and DLSS + lite 4x in a large window both
165 fps, 0 missed refreshes. Release vs developer build: identical frames for VSR, FSR and the new DLSS + DLSS
frame generation 4x job (`6e633958…`).

The first run ([output-2026-11-28-v0.5.0-run1.md](output-2026-11-28-v0.5.0-run1.md)) had one bad row: the large-window
DLSS run at 29 fps with 138 missed refreshes, right after the live-input row that also had 101 missed refreshes. The
same command repeated twice with the release build and once with the developer build ran at 165 fps; the full re-run
above is clean. The desktop was busy, as seen before (memory: missed-refresh counts are noisy here).

Found while building: Ubuntu 24.04's Vulkan headers only know the old name of the optical flow format
(`VK_FORMAT_R16G16_S10_5_NV`, an alias of `..._SFIXED5_NV` in newer headers); fixed before the release.

## 0.6.0 (2026-11-29)

[output-2026-11-29-v0.6.0.md](output-2026-11-29-v0.6.0.md): tarball 13 MB.
- **What's new in the tarball:** the DLSS 5 helper (`lib/nitid/dlss5/nitid-dlss5-helper.exe` + `nvngx.dll`, built with MinGW in the Ubuntu
  image) and `bin/nitid-setup-dlss5`. The dependency check passes (the helper's PE files are not ELF, so they need nothing from the host),
  and the smoke test checks both PE files.
- **Install.** `nitid-setup-dlss5` installed the S11 DLL (recognised as the tested 310.8.0 copy) into a temporary `XDG_DATA_HOME`.
- **Playback.** `nitid --enhance dlss5` from the tarball, sintel 1080p in the default window with VSR high and VFX frame gen
  every refresh:
  - helper ready after 755 ms (GE-Proton11-12), DLSS 5 5.38 ms per frame (GPU 4.19);
  - 165 fps, 0 missed refreshes, 21 late frames;
  - no helper processes or `/dev/shm` files left afterwards.
- **Release vs developer build.** Identical frames for VSR, FSR, DLSS + DLSS frame gen 4x, and the new VSR high + DLSS 5 job (`377f50d1…`).
- **Earlier rows.** The DLSS 4/5 rows from 0.5 are unchanged.

## 0.7.0 (2026-11-29)

[output-2026-11-29-v0.7.0.md](output-2026-11-29-v0.7.0.md): tarball 13 MB.
- **What's new in the tarball:**
  - the helper with DLSS 5 layers (protocol 2, the mix shader built in);
  - `--enhance-layer`;
  - screen capture that asks every time.
- **Playback:**
  - **one layer:** helper ready after 779 ms, DLSS 5 5.61 ms per frame, 165 fps, 0 missed refreshes;
  - **two layers** (default + cinematic with strength 50% and colour change 0): 9.85 ms per frame (GPU 8.62), 165 fps, 1 missed refresh.
  - **Cleanup:** no helper processes or `/dev/shm` files left afterwards.
- **Release vs developer build.** Identical frames for all earlier jobs, including DLSS 5 (`377f50d1…`, unchanged since 0.6.0), and for the new
  two-layer job (`006ac2a7…`).
- **Found and fixed during this test.**
  - **Leftover helper.** The first run found a helper from an earlier developer-build run still running, busy, after its Nitid was gone.
    The helper now has a watchdog thread, never blocks on GPU timestamps, and Nitid ends it by its pid
    ([tests/v0.7/02 F](../../v0.7/02-dlss5-layers/NOTES.md)). In the final run, 0 were left.
  - **The test itself.** It found the DLSS 5 DLL only after pointing `XDG_DATA_HOME` into its temp folder, and that broke once the separate DLL copy was removed. Fixed.
- **Noise.** One run of the 4K DLSS lite window showed 29 fps and 101 missed refreshes. The final run of the same build showed 165 fps and 0 missed:
  that was the desktop, as noted before. The 22 missed refreshes on the live test pattern are the same kind of burst.

## 0.8.0 (2026-11-29)

[output-2026-11-29-v0.8.0.md](output-2026-11-29-v0.8.0.md): tarball 13 MB.
- **What's new in the tarball:**
  - the bundled FFmpeg now also has NVENC and the MKV / MP4 / MOV muxers (deps r2, still LGPL);
  - `nitid-cli export / camera / presets`;
  - recording, picture adjustments and configurable keys in the player.
- **Recording** (`--record`, sintel, VSR + VFX frame gen per refresh, 6 s): 984 HEVC frames 2048x1152 with AAC; 165 fps, 7 missed refreshes.
- **Virtual camera** (`nitid-cli camera` into `/dev/video42`, read by FFmpeg): 1920x1080 YUYV, 48 frames in 2 s (24 fps); 0 frames late.
- **Presets:** `nitid-cli presets save Rel ...` then `nitid --preset Rel` gives FSR 1 + colour + frame gen off, as saved.
- **Release vs developer build:**
  - **Frames:** identical for all earlier jobs and the new picture-adjustments job (`0d4708b1…`).
  - **Export:** a 2560x1440 NVENC export from each build decodes to identical frames (`bf8b2edc…`), at 10.2x real time.
- **DLSS 5:** one and two layers as in 0.7.0; no helper processes or shared files left.

## 0.9.0 (2026-11-29)

[output-2026-11-29-v0.9.0.md](output-2026-11-29-v0.9.0.md): tarball 13 MB.
- **What's new in the tarball:** nothing a user sees. `nitid` is now built on the shared app core (`apps/core`), and
  libnitid has texture output (for `nitid-qt` in 0.10).
- **Same as 0.8.0:** every player run (VSR + frame gen, FSR + seek, frame gen HIGH + compare, live input, DLSS,
  DLSS 5 one and two layers, recording: 984 HEVC frames with AAC, camera, presets).
- **Release vs developer build:** identical frames for all six jobs (the same hashes as 0.8.0).
- **The first run** ([output-2026-11-29-v0.9.0-run1.md](output-2026-11-29-v0.9.0-run1.md)) had three player rows
  changed from outside: frame generation switched to DLSS (the D key), the recording ended after 3 frames (a seek
  ends it), and the two-layer DLSS 5 row ended "starting" (E: off and on again). The test windows take the keyboard
  focus, so typing on the desktop reaches them. Its two-layer bench of the developer build also differed once; three
  repeats and the second full run gave the 0.8.0 hashes. The second run, with nobody typing, matched 0.8.0 in every
  row.

## 0.10.0 (2026-11-30)

[output-2026-11-30-v0.10.0.md](output-2026-11-30-v0.10.0.md): tarball 38 MB (was 13 MB: Qt 6.12.1 for `nitid-qt`).
- **nitid-qt from the tarball** (bundled Qt, found through `bin/qt.conf` and RPATH): plays with the controls and the
  settings panel at 165 fps, sound in sync (A/V −1.1 ms), no Qt warnings; two DLSS 5 layers while recording (HEVC
  2048x1152 with AAC, no helper left); its picture is bit for bit the tarball `nitid`'s; the open screen runs.
- **Everything else as 0.9.0:** every `nitid` row, the camera, presets, and identical frames to the developer build in
  all seven jobs (the same hashes as 0.9.0).
- **The test found a real bug:** `nitid-qt` from the tarball couldn't load its interface ("Module NitidQt contains no
  type named Main"). Its QML was embedded outside Qt's standard place (`NO_RESOURCE_TARGET_PATH`); in the build tree it
  still worked because Qt found the module's folder next to the program. Fixed (QML under `qrc:/qt/qml/NitidQt`),
  checked with that folder hidden, then the full test above.
- **Test script fixes:** the newest tarball in `out/` is now picked in version order (`0.9.0` sorted after `0.10.0`,
  so two runs tested the old tarball); `nitid-qt` added to the test.

## 0.10.1 (2026-11-30)

[output-2026-11-30-v0.10.1.md](output-2026-11-30-v0.10.1.md) (`--no-build`: the tarball was built just before with
`packaging/linux/docker-build.sh`, 38 MB). `nitid-qt` fixes only (fullscreen freeze, control lag).
- **Same as 0.10.0:** identical frames to the developer build in all seven jobs (the same 14 hashes as 0.10.0);
  `nitid-qt`'s picture bit for bit the tarball `nitid`'s; two DLSS 5 layers while recording (HEVC 2048x1152 with AAC,
  no helper left); no Qt warnings.
- **Noisy desktop during the run:** missed refreshes were up in every row, `nitid`'s too (unchanged code), and the
  `nitid-qt` playback row showed A/V −23 ms. Repeated three times right after: 165 fps, 0 missed refreshes, A/V
  −2.0 / −2.3 / −2.2 ms.
- **Camera row skipped:** v4l2loopback wasn't loaded (loading it needs sudo); the camera code didn't change.
- **Fullscreen** (tests/v0.10/02 on this tarball, 5 runs per case): 0 of 15 froze, no GPU faults
  ([output](../../v0.10/02-nitid-qt-fullscreen/output-2026-11-30-v0.10.1.md)).

## 0.10.2 (2026-11-30)

[output-2026-11-30-v0.10.2.md](output-2026-11-30-v0.10.2.md) (`--no-build`; the tarball was built just before with
`packaging/linux/docker-build.sh`, 38 MB). The change: the virtual camera sets up its own device (polkit prompt).
- **Same as 0.10.1:** identical frames to the developer build in all seven jobs (the same 14 hashes as 0.10.0 and
  0.10.1); `nitid-qt`'s picture bit for bit the tarball `nitid`'s; two DLSS 5 layers while recording; no Qt warnings;
  nitid-qt played at 165 fps, 0 missed refreshes, A/V −2.2 ms.
- **Camera row ran again:** a "Nitid Camera" `/dev/video42` added for the test (`v4l2loopback-ctl add`), 144 frames in
  6 s, FFmpeg read 48 in 2 s. Removed afterwards.
- **Missed refreshes:** some rows had 12–47, others 0. 0.10.1's run was noisy in other rows; the drawing code
  didn't change.
- **The new setup from this tarball** (tests/v0.10/03, cases H and I): nitid added its device beside OBS's after the
  password; nitid-qt with Cancel: "not set up (the password prompt was cancelled, ...)"; 0 missed refreshes while the
  prompt was open ([output](../../v0.10/03-camera-setup/output-2026-11-30.md)).

## The camera in release tests (from 2026-11-30): automatic, nobody waits

- **No sudo, no password window:** the release test never asks for either.
- **The camera row:** it runs on a "Nitid Camera" device if one is loaded (any number), and is skipped otherwise.
- **The password window test** (tests/v0.10/03, needs a person) runs only when the release changes the camera
  setup. The release test prints whether it changed since the last tag:
  - any change in `camera_setup.*`;
  - camera lines in the player, the apps' camera buttons, or `v4l2_camera.cpp`.
- **Checked on old releases:** it said "changed" for 0.10.2 (against v0.10.1) and "unchanged" for 0.10.1 (against
  v0.10.0).

## 0.11.0 (2026-11-30)

[output-2026-11-30-v0.11.0.md](output-2026-11-30-v0.11.0.md) (`--no-build`; the tarball was built just before with
`packaging/linux/docker-build.sh`, 39 MB). New: subtitles; libass 0.17.4, FriBidi 1.0.16 and HarfBuzz 11.2.1 are
bundled.
- **Same as 0.10.2:** identical frames to the developer build in all seven jobs (the same 14 hashes as 0.10.0 to
  0.10.2), and the same host libraries (fontconfig and FreeType were already needed; libass and its two libraries are
  in `lib/`).
- **Pacing:** every playback row at 165 fps with 0-1 missed refreshes. nitid-qt's picture is bit for bit the
  tarball nitid's, with no Qt warnings.
- **Subtitles (new row):** the MKV's ASS track (its own fonts, a sign at the top) at 6 s. The tarball, with the
  bundled libass 0.17.4, gives a picture **identical bit for bit** to the developer build's (Arch's libass 0.17.5).
  `nitid-cli export --sub-track 2` burns it in (48 frames).
- **Camera:** the row was skipped (no "Nitid Camera" device loaded; never a password).
- **"Camera setup CHANGED" was a false alarm:** the change check matched the new subtitle checkbox "In recordings
  and the camera" in `player_ui.cpp`. `camera_setup.*` and the camera code didn't change, so the password prompt
  test wasn't needed.

## 0.12.0 (2026-12-01)

[output-2026-12-01-v0.12.0.md](output-2026-12-01-v0.12.0.md) (`--no-build`; the tarball was built just before with
`packaging/linux/docker-build.sh`, 39 MB). New: playback speed; SoundTouch 2.4.1 is bundled.
- **Same as 0.11.0:**
  - identical frames to the developer build in all seven jobs (the same 14 hashes);
  - the subtitle picture bit for bit the developer build's;
  - nitid-qt's picture bit for bit the tarball nitid's, with no Qt warnings.
- **Host libraries:** the same list. The dependency check now also allows glibc's `libmvec.so.1`, which SoundTouch
  (built with `-Ofast`) uses and which every x86_64 glibc has.
- **Camera setup:** unchanged since v0.11.0, so no password test was needed. The camera row was skipped (no
  device).
- **Missed refreshes:** the live-input row had 38 and the recording row 96 in this run. Repeated on the tarball: live
  0 / 0 / 1.
  - The recording row, interleaved with the published 0.11.0, five runs each: 0.11.0 had 3 / 0 / 0 / 0 / 110 and
    0.12.0 had 0 / 0 / 0 / 8 / 81.
  - Both versions show the same occasional bursts on this desktop, so it isn't a regression. At 1× the speed code
    is not in the way: the clock multiplies by 1, and the sound skips SoundTouch.

## 0.12.1 (2026-12-01)

[output-2026-12-01-v0.12.1.md](output-2026-12-01-v0.12.1.md) (`--no-build`; tarball built just before, 39 MB). New:
the app icon and menu entries (`share/icons`, `share/applications`), the MIT `LICENSE`, the setup scripts installed
by CMake, the `/usr/lib/nitid` runtime folders. The AUR packages are tested separately in
[tests/v0.12/02-aur-packages](../../v0.12/02-aur-packages/NOTES.md); this release's run passed (versions 0.12.1, the
icon in both players' packages).
- **Same as 0.12.0:**
  - identical frames to the developer build in all jobs, and the same export;
  - the subtitle picture bit for bit the developer build's;
  - nitid-qt's picture bit for bit the tarball nitid's.
- **Camera setup:** unchanged since v0.12.0, so no password test was needed. The camera row was skipped (no device).
- **Missed refreshes:** 26 and 27 in the first two rows (lq_540p, the 4K AV1), 102 in the two-DLSS-5-layers row and
  49 in the recording row. 0.12.0's run had its bursts in other rows (live input 38, recording 96).
  - Interleaved with the published 0.12.0's tarball, 6 s each, three rounds of both first rows: 11 of 12 runs had
    0 missed refreshes; the one burst (30) was a 0.12.1 4K run, the other two 0.12.1 4K runs had 0.
  - The same occasional bursts as before on this desktop, so not a regression. 0.12.1 changes no playback code
    (only where the runtimes are looked for, and the window's app id).

## 0.12.2 (2026-12-02)

[output-2026-12-02-v0.12.2.md](output-2026-12-02-v0.12.2.md) (tarball built by the run, 39 MB). New: `info` shows
where each runtime came from. This PC now has the AUR's runtimes in `/usr/lib/nitid`, so "Before nitid-setup-vfx" finds
them ("installed for all users") instead of reporting them missing. After the setup scripts, their per-user copies
win ("your user's copy"). The missing-runtime messages are tested in
[tests/v0.12/03-runtime-messages](../../v0.12/03-runtime-messages/NOTES.md).
- **Same as 0.12.1:**
  - identical frames to the developer build in all six jobs, and the same export;
  - the subtitle picture bit for bit the developer build's;
  - nitid-qt's picture bit for bit the tarball nitid's.
- **Camera setup:** unchanged since v0.12.1, so no password test was needed. The camera row was skipped (no device).
- **Missed refreshes:** 109 in the single-layer DLSS 5 row (0.12.1 had 0 there), 110 in the two-layer row, 31 in the
  recording row and 13 in nitid-qt's first row; all other rows 0.
  - Interleaved with 0.12.1, three rounds of the DLSS 5 row: 0.12.1 had 1, 111 and 3, and 0.12.2 had 1, 1 and 0.
  - The same occasional bursts as before on this desktop, so not a regression. 0.12.2 changes no playback code.

## 0.13.0 (2026-12-11)

[output-2026-12-11-v0.13.0.md](output-2026-12-11-v0.13.0.md) (tarball built by the run, 39 MB). New in 0.13: the
playlist, resume, sound tracks and chapters, tested in [tests/v0.13](../../v0.13/README.md).
- **Same as 0.12.2:**
  - identical frames to the developer build in all six jobs, and the same export;
  - the subtitle picture bit for bit the developer build's;
  - nitid-qt's picture bit for bit the tarball nitid's.
- **Camera setup:** unchanged since v0.12.2, so no password test was needed. The camera row was skipped (no device).
- **The 0.13 tests on the tarball's programs** (`tests/v0.13/0x-*/run.sh <tarball>/bin`): 01 sound tracks 19 / 19,
  02 chapters all, 04 resume 19 / 19 (the bundled FFmpeg reads the chapters and the AC-3 track too).
  - 03 playlist: 10 / 10 in two runs. One earlier run failed in nitid-qt only: its window drew 118 frames in
    ~9 s during the second file (a window the desktop stops sending frames to does that); three timed reruns of the
    same case played 1 → 2 → 10 on time. That run also found the test's tone check too strict (the A/V sync resamples
    by up to 1 %, so 700 Hz read as 700 / 710): `tests/v0.13/tones.py` now merges tones within 2 %.
- **Missed refreshes:** 44 in the frame generation HIGH + compare row, 38 in the DLSS-G lite 4x 4K row, 80 in the
  recording row, 110 / 112 in the DLSS 5 rows (as in 0.12.2), 3 in nitid-qt's second row; the rest 0.
  - Interleaved with the published 0.12.2 tarball (sound to a null sink): DLSS-G lite 4x: 0.12.2 36 / 14 / 0,
    0.13.0 36 / 0 / 0; recording: 0.12.2 0 / 79 / 79, 0.13.0 80 / 1 / 80; frame gen HIGH + compare, 8 rounds:
    0.12.2 0 / 43 / 1 / 43 / 44 / 43 / 0 / 0, 0.13.0 43 / 43 / 43 / 44 / 0 / 43 / 41 / 0.
  - Both versions show the same values (HIGH settles at either ~0 or ~43 missed refreshes: the known "frame
    generation HIGH misses some refreshes" item in PLAN.md), so not a regression. 0.13 doesn't change the rendering
    path.

## 0.14.0 (2026-12-12)

[output-2026-12-12-v0.14.0.md](output-2026-12-12-v0.14.0.md) (tarball built by `docker-build.sh` before the run, 39
MB; driver 620.85.02, new since 0.13.0). New in 0.14: the desktop's media controls (MPRIS), nitid-qt playing on while
minimized, the user guide in `share/doc/nitid`; tested in [tests/v0.14](../../v0.14/README.md).
- **Same as 0.13.0:**
  - identical frames to the developer build in all six jobs, and the same export;
  - the subtitle picture bit for bit the developer build's;
  - nitid-qt's picture bit for bit the tarball nitid's; no Qt warnings.
- **Camera setup:** unchanged since v0.13.0, so no password test was needed. The camera row was skipped (no device).
- **The 0.13 and 0.14 tests on the tarball's programs** (`run.sh <tarball>/bin`): v0.13 01–04 and v0.14 01 (MPRIS),
  02 (minimized) all pass.
- **Three rows ran badly in this run, from the desktop, not the build:** the first 540p row (29 fps, 154 missed
  refreshes, and "no upscale needed": the window wasn't the size the player asked for), the 540p DLSS row (29 fps,
  107) and the DLSS-G lite 4x 4K row (29 fps, 129). The desktop was in use during the run (Chrome active, a
  nitid-qt started from the app menu just before). Rerun interleaved with the published 0.13.0 tarball, two rounds:
  - 540p: 0.13.0 VSR high, 0 / 30 missed; 0.14.0 VSR high, 0 / 0.
  - 540p DLSS + DLSS-G: 0.13.0 0 / 3; 0.14.0 0 / 0.
  - DLSS-G lite 4x 4K: 0.13.0 0 / 0; 0.14.0 13 / 0.
  - All at 165 fps; the same as 0.13.0. The other rows: frame gen HIGH + compare 0 missed (45 late), DLSS 5 2 / 1,
    recording 1, nitid-qt 0 / 1; the rest 0 to 2.

## 0.14.1 (2026-12-15)

[output-2026-12-15-v0.14.1.md](output-2026-12-15-v0.14.1.md) (tarball built by `docker-build.sh` before the run, 41
MB; driver 620.85.02). New in 0.14.1: a message box when a player can't start or its GPU fails and there is no
terminal, plainer driver messages; tested in [tests/v0.14/03](../../v0.14/03-error-popup/NOTES.md).
- **Same as 0.14.0:** identical frames to the developer build in all six jobs, and the same export (`bf8b2edc…`);
  the subtitle picture bit for bit the developer build's; nitid-qt's picture bit for bit the tarball nitid's.
- **The 0.14 tests on the tarball's programs** (`run.sh <tarball>/bin`): v0.14 01 (MPRIS), 02 (minimized) and 03
  (the message box: [output](../../v0.14/03-error-popup/output-2026-12-15-tarball.md)) all pass.
- **Missed refreshes:** every row at 165 fps (nitid-qt 164); 0 to 4 missed, except the two 1080p sintel rows (7 and
  12). The render path didn't change in 0.14.1 and 0.14.0's run had larger bursts from desktop use (up to 154,
  normal when rerun), so this is the usual desktop noise; not rerun.
- **Camera setup:** unchanged, no password test; the camera row skipped (no device).

## Findings

- **The DLSS runtime comes from NVIDIA's GitHub SDK repository** (raw files at a pinned tag, SHA-256 checked by
  `nitid-setup-dlss`); only NVIDIA's tiny static loader is compiled into Nitid's separate DLSS module.
- **NVIDIA's `nvidia-vfx` wheel is only on pypi.nvidia.com.** On PyPI there is just a 3.7 KB stub source
  package. `nitid-setup-vfx` pins the wheel URL and its SHA-256.
- **The wheel's libraries need its folder layout.** `libVideoFX.so` and the effect libraries load the CUDA
  runtime through `RPATH $ORIGIN/../../nvidia_vfx.libs`, so the script keeps `nvvfx/libs/` and
  `nvidia_vfx.libs/` side by side.
- **Linking without a GPU driver:** the build machine has only CUDA's link stub `libcuda.so`, but linking the
  programs checks libnitid's own needs (`libcuda.so.1`, and FFmpeg's `libswresample`). The release build gives
  the linker `-rpath-link` to a `libcuda.so.1` made from the stub. The binaries still need the real driver
  library.
- **Older distros:** the binaries need glibc 2.38 and libstdc++ from GCC 13, not GCC 14, although GCC 14
  compiled them. They run on Ubuntu 24.04+, Debian 13+, Fedora 39+ and Arch. CI checks that they start on
  Ubuntu 24.04, Debian 13, Fedora and Arch containers.

## Storage

- Docker image `nitid-build:ubuntu-24.04`: 1.9 GB on `/`, kept for future releases.
- Build volume `nitid-release-work`: 205 MB.
- Test files go to `/tmp` and are removed at the end. Only the tarball is written to `out/` (git-ignored).
