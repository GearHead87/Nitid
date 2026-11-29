# 0.10 step 1: nitid-qt against nitid

- **Result:** ✅ **nitid-qt does what nitid does: same text, picture, behaviour and timing.** (The first run was
  made while a game held the GPU; the re-run on 2026-11-30 with the GPU free is the result.)
  - **Same text:** `--help` (only the program name differs) and `--keys` are identical.
  - **Same picture:** without controls, `nitid-qt`'s window picture is bit for bit `nitid`'s (letterboxed video, VSR
    upscaling 540p → 720p, compare view).
  - **Same behaviour:** the scripted run (19 keys, two presets, recording on / off, panels, a pause, a seek) prints the
    same 106 lines (numbers masked).
  - **Same timing:** 165 fps at 165 Hz with frame generation per refresh and off; recording 984 / 983 frames; live input
    60 fps in, 1640 / 1639 out, 28.9 / 26.2 ms capture -> screen (nitid measured, nitid-qt estimated); DLSS 5 two layers
    9.78 / 9.68 ms. Missed refreshes come in bursts on this desktop for both apps (nitid 207 in one run, nitid-qt 288
    in another, 0-11 otherwise).
  - **Works:** recording with sound (1140 frames 1920x1080, AAC), DLSS 5 with two layers (same cost as `nitid` in the
    same conditions), fullscreen and back with panels (no Nitid validation messages; 18 of Qt 6.12.0's own), the
    open screen without a file, the panels opened by keys.
- **Date:** 2026-11-29
- **How to run:** `tests/v0.10/01-nitid-qt/run.sh` (opens windows; don't type, and don't run a game: see below)
- **Full output:** [output-2026-11-30.md](output-2026-11-30.md) (GPU free); first run:
  [output-2026-11-29-gpu-busy.md](output-2026-11-29-gpu-busy.md)

## The first run: the GPU was busy

The first run happened while the user was playing Cyberpunk 2077 (98 % GPU, 10 GB of its memory). Both apps showed it:
188–278 "fps" on a 165 Hz display, DLSS 5 at 19.7 ms for two layers (about 10 ms with the GPU free), and `nitid`'s
live-input run got no frames. Its timing sections were run again with the GPU free (above); the rest did not
depend on timing and matched both times.

## Found and fixed

- **The QML started with empty values** (the state arrived after the interface loaded): the seek bar's range became
  NaN and stayed so. The bridge now fills the state before the QML loads.
- **Choice boxes and the DLSS 5 layer tabs could show the wrong entry** ("Layer 2" highlighted while the editor
  showed layer 1). A ComboBox resets its index when its list is replaced (the "Frames" list is rebuilt when the
  refresh rate updates): choice boxes now set their index explicitly. The layer tabs: logging showed the editor on
  layer 1 while Qt's TabBar had moved its own current tab to the last one added; setting it back didn't stick, so the
  tabs are now plain buttons highlighted from Nitid's own "layer shown" value. Checked: layer 1 shows Default, layer
  2 Cinematic (interface-2.jpg).
- **Basic style colours:** slider fills and highlighted buttons used the palette's "dark" (nearly black here); now
  Nitid's green.

## Images (Qt's grab of Nitid's own window)

- [interface-1.jpg](interface-1.jpg): settings (P) and stats (I) panels, control bar.
- [interface-2.jpg](interface-2.jpg): settings with two DLSS 5 layers (after the tab fix), DLSS 5 on the picture.
- [interface-3.jpg](interface-3.jpg): the keys panel (F1).
