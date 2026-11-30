# 0.12 step 1: playback speed

- **Result:** ✅ **0.25× to 4× works in nitid and nitid-qt.**
  - The picture moves at the chosen speed.
  - The sound stays in sync and keeps its pitch.
  - The display runs at 165 fps with 0 missed refreshes at every speed.
- **Date:** 2026-12-01 (dev build; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.12/01-speed/run.sh`
  - Windows open; don't type.
  - The sound goes only to a null sink the script makes with `pactl` (no root) and removes at the end, never to the
    speakers. It is recorded from there for the pitch check.
- **Full output:** [output-2026-12-01.md](output-2026-12-01.md)

## How it works

- **Video:** the display clock advances `speed` × the refresh period per refresh. The frame planner (render-ahead)
  gets source frames per refresh × speed.
  - Frame generation per refresh fills slow motion: at 0.25×, 24 fps Sintel is 6 real frames a second, shown at
    165 distinct frames a second.
  - With frame generation off and a speed faster than the display, it prepares only the frames that will be shown.
- **Sound:** the decoder thread runs the sound through SoundTouch (tempo change, pitch kept) before the ring buffer.
  - One ring sample is then `speed` / 48000 s of the file, and the A/V maths (resync, the ±1 % follow) scale by it.
  - Changing the speed restarts the sound from where the picture is (one resync).
  - At 1× SoundTouch is skipped: the same sound path as 0.11.
- **Other outputs:** recordings keep the video's own time; export and live input run at 1×.

## Results

| | Check | Result |
|---|---|---|
| A | Position after 4 s / 8 s of playing, 0.25× .. 4× (Sintel, VSR + frame gen) | Within 0.1 s of speed × time at every speed (e.g. 2×: 8.00 / 16.00 s; 4×: 16.00 / 32.10 s). A/V within ±0.4 ms at the end (max 9.3 ms), 1 resync (the start), 0 underruns, 165 fps, 0 missed refreshes |
| B | Pitch: a 440 Hz tone at 0.25×, 0.5×, 1×, 1.5×, 2×, 4× | 439.0 to 440.3 Hz at every speed (the FFT's step is 0.33 Hz). A plain resample would give 110 to 1760 Hz |
| C | Keys 9 9 9 Backspace 8 8 while playing, both apps | 1.25× → 1.5× → 1.75× → 1× → 0.75× → 0.5× in nitid and nitid-qt. Both ended at 7.7 s; 0 missed refreshes; A/V +0.1 ms; one resync per change; 0 underruns |
| D | Slow motion, 8 s | 1×, 0.5×, 0.25×: 1312-1313 frames shown each (165 fps), of them 1262-1265 generated |
| E | Subtitles and seek at 2× | Lines at 2 s and 6 s of the video, none at 13 s. A seek to 30 s: 36 s 3 s later (2×), A/V −0.6 ms |
| F | Recording at 2× for 5 s | A 10.0 s file (the video's time; it plays at normal speed) with the file's sound |

The control bar's speed button (nitid: a button and a popup; nitid-qt: a button and a menu) was checked in
captures of the apps' own windows: "1.5x", highlighted when not 1×.

## Found while testing

- **The tarball's dependency check stopped on `libmvec.so.1`.** SoundTouch is built with `-Ofast`, which uses
  glibc's vector maths library. That library is part of glibc on every x86_64 system, so it is now on the allowed
  list.

## Not tested

- **Listening by ear.** The pitch check measures a pure tone; speech and music quality at 3-4× are SoundTouch's.
- **The menus by mouse:** they call the same `Player::set_speed` as the keys.
