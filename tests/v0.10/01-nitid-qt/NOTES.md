# 0.10 step 1: nitid-qt against nitid

- **Result:** ⏳ **partly done.** Everything that doesn't depend on timing matches `nitid`; the timing checks have to
  be run again with the GPU free.
  - **Same text:** `--help` (only the program name differs) and `--keys` are identical.
  - **Same picture:** without controls, `nitid-qt`'s window picture is bit for bit `nitid`'s (letterboxed video, VSR
    upscaling 540p → 720p, compare view).
  - **Same behaviour:** the scripted run (19 keys, two presets, recording on / off, panels, a pause, a seek) prints the
    same lines; the one extra line ("frame generation can't keep up") is timing, from the busy GPU (below).
  - **Works:** recording with sound (1140 frames 1920x1080, AAC), DLSS 5 with two layers (same cost as `nitid` in the
    same conditions), fullscreen and back with panels (no Nitid validation messages; 18 of Qt 6.12.0's own), the
    open screen without a file, the panels opened by keys.
- **Date:** 2026-11-29
- **How to run:** `tests/v0.10/01-nitid-qt/run.sh` (opens windows; don't type, and don't run a game: see below)
- **Output so far:** [output-2026-11-29-gpu-busy.md](output-2026-11-29-gpu-busy.md)

## Not valid in this run: the GPU was busy

This run happened while the user was playing Cyberpunk 2077 (98 % GPU, 10 GB of its memory). Both apps showed it:
188–278 "fps" on a 165 Hz display, DLSS 5 at 19.7 ms for two layers (about 10 ms with the GPU free), and `nitid`'s
live-input run got no frames. Sections E (pacing), G (live input) and the timing in I are to be run again; the rest
does not depend on timing.

## Found and fixed

- **The QML started with empty values** (the state arrived after the interface loaded): the seek bar's range became
  NaN and stayed so. The bridge now fills the state before the QML loads.
- **Choice boxes and the DLSS 5 layer tabs could show the wrong entry** (interface-2.jpg: "Layer 2" selected,
  showing "Default" for a "Cinematic" layer). A ComboBox resets its index when its list is replaced (the "Frames"
  list is rebuilt when the refresh rate updates), and a TabBar can move its current tab when tabs are added. Both
  now set their index explicitly. To be checked in the rerun.
- **Basic style colours:** slider fills and highlighted buttons used the palette's "dark" (nearly black here); now
  Nitid's green.

## Images (Qt's grab of Nitid's own window)

- [interface-1.jpg](interface-1.jpg): settings (P) and stats (I) panels, control bar.
- [interface-2.jpg](interface-2.jpg): settings with two DLSS 5 layers (before the tab fix; the picture is a dark shot).
- [interface-3.jpg](interface-3.jpg): the keys panel (F1).
