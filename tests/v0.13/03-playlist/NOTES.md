# 0.13 step 3: the playlist (next file)

- **Result:** ✅ **Opening one video makes its folder the playlist in episode order, and the next files play by
  themselves; files and folders on the command line play in the order given; F7 / F8, `--no-folder` and
  `--no-next` work; both players show the buttons and the Playlist panel.**
- **Date:** 2026-12-11 (dev build 0.13.0; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.13/03-playlist/run.sh [bin dir]` (windows open; don't type; the sound goes to a null
  sink and is recorded from there). Test media from `tests/v0.13/make-media.sh`: `series/` holds Episode 1, 2 and 10
  (red / green / blue, 300 / 500 / 700 Hz, 4 s each), `notes.txt` and a hidden `.partial.mp4`.
- **Full output:** [output-2026-12-11.md](output-2026-12-11.md)

## How it works

- **Which files** (`apps/core/src/playlist.cpp`):
  - One file (command line, dialog, drop): the video files in its folder, in natural order ("Episode 2" before
    "Episode 10", digits compared as numbers, case ignored); hidden files and non-videos are left out. `--no-folder`:
    only that file.
  - Several files or a folder on the command line, or several files dropped on the window: those, in that order (a
    folder adds its videos).
  - Opening a file that is already in the playlist plays it from there (the playlist stays).
- **Next file:** at the end of a file the next one plays (a file that fails to open is skipped). `--no-next` stops
  at the end of each file; `--exit-at-end` quits there. Test runs with `--quit-after` or `--capture-at` go on only
  through files given on the command line, so older tests that open one file from `results/media` still stop at its
  end.
- **Keys and controls:** F7 / F8 (also the keyboard's previous / next media keys), `|<` `>|` in the control bar
  (shown with two or more files), and the Playlist panel (F6 or "List"): click a file to play it.
- **The terminal** prints the playlist once when it is made, with the file playing marked.

## Results

| | Check | Result |
|---|---|---|
| A | One file, no test options (as from the app menu), both players | ✅ Episode 1 → 2 → 10 played by themselves, 300 → 500 → 700 Hz heard; notes.txt and .partial.mp4 left out |
| B | A folder; two files in a chosen order | ✅ 1 → 2 → 10; 10 → 1 |
| C | F8, F7 ×3 from Episode 2, both players | ✅ 2 → 10 → 2 → 1 → "this is the first file" |
| D | `--no-folder` + F8; `--no-next` with two files | ✅ "No other files"; only Episode 1 played |
| E | Window captures (Nitid's own window) | ✅ `|<` `>|` buttons ([nitid-qt](bar-nitid-qt.png)), the panel with Episode 2 highlighted: [nitid](panel-nitid.png), [nitid-qt](panel-nitid-qt.png) |

## Not tested

- Dropping several files on the window (no drag and drop in the tests): it calls `Player::open_files()`, the same
  playlist code as several files on the command line (B).
- Clicking a file in the panel: it calls `play_index()`, as F7 / F8 do (C).
