# 0.13 step 2: chapters

- **Result:** ✅ **Chapters are read from the file and work the same in nitid and nitid-qt: ' and ; land where
  expected, the seek bar shows a mark per chapter, and the Playlist panel lists them with the current one
  highlighted.**
- **Date:** 2026-12-11 (dev build 0.13.0; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.13/02-chapters/run.sh [bin dir]` (windows open; don't type; the sound goes to a null
  sink). Test media from `tests/v0.13/make-media.sh`: `tracks.mkv` has chapters at 0 s "Opening", 6 s "The Middle",
  12 s (no title) and 18 s "Chapter 04 - End".
- **Full output:** [output-2026-12-11.md](output-2026-12-11.md)

## How it works

- **Engine:** `Engine::chapters()` reads the file's chapters (FFmpeg's `AVChapter`), in the video's time (the
  container start subtracted, like the sound). `chapter_at()` and `chapter_label()` are shared helpers: a chapter
  without a title is "Chapter 3", and one whose title already says "Chapter …" isn't doubled.
- **Keys:** **'** goes to the next chapter (on the last one: a notice). **;** goes back to the start of the chapter
  playing when more than 3 s into it, else to the one before (before the first chapter: to 0).
- **Players:** a mark on the seek bar at each chapter start (nitid: drawn over the ImGui slider where its grab would
  be; nitid-qt: a Repeater inside the Slider), the chapter's name in the seek bar's tooltip, and the Playlist panel
  (F6 / "List") lists the chapters with their times. Clicking one goes there.

## Results

| | Check | Result |
|---|---|---|
| A | The chapters read | ✅ 4, the same times and names as FFmpeg |
| B | ' ×4, then ; at 20 s, 16 s, 12.5 s (both players) | ✅ 6 → 12 → 18 → "last one" → 12 (2 s in: the one before) → 12 (4 s in: this one's start) → 6 |
| C | A file without chapters | ✅ "none in this file" |
| D | Window captures (Nitid's own window) | ✅ seek bar marks at 6 / 12 / 18 s in both: [nitid](seekbar-nitid.png), [nitid-qt](seekbar-nitid-qt.png); chapter list with "Chapter 2: The Middle" highlighted at 7.5 s: [nitid](panel-nitid.png), [nitid-qt](panel-nitid-qt.png) |

## Not tested

- Clicking a chapter in the list or hovering the seek bar (no mouse in the tests): the click calls the same
  `seek_chapter()` as the keys.
- Files whose video starts after 0 (MPEG-TS): the chapter times subtract the video's start like the sound does, but
  no such test file has chapters.
