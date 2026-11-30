# 0.11 step 1: subtitles in nitid and nitid-qt

- **Result:** ✅ **Every check passes, in both apps.** The subtitles are drawn at the right times and stay sharp on
  generated frames. nitid-qt's pictures are bit for bit nitid's. Pacing is unchanged (165 fps, 0 missed refreshes).
- **Date:** 2026-11-30 (dev build; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.11/make-media.sh` once (makes the test files), then `tests/v0.11/01-subtitles/run.sh`.
  Windows open; don't type. The tests use the apps' own window captures only, never the desktop.
- **Full output:** [output-2026-11-30.md](output-2026-11-30.md)

## The test files ([make-media.sh](../make-media.sh), nothing downloaded)

- **`sintel_subs.mkv`:** the Sintel trailer with four subtitle tracks and an attached font.
  1. English SRT (default)
  2. French ASS: its own fonts and colours, plus a sign placed at the top with `\pos`
  3. PGS boxes, made by [make_sup.py](../make_sup.py)
  4. Japanese SRT, marked forced
- **`sintel_subs.en.srt`** beside it: loaded by itself.
- **External files:** UTF-8, UTF-16 and Windows-1252 SRT; an Arabic SRT in Windows-1256; WebVTT; ASS; PGS `.sup`;
  and a broken file.
- **Line times:** 1-4, 5-8, 9-12 (two rows) and 14-18 s.

## What was checked

How to read the tables:
- "Drawn" is where a capture differs from the same moment with subtitles off: the subtitles' box and pixel count.
- Frame generation and upscaling are off, so every run shows the same frame at a given time (except in H, which
  tests frame generation).

| | Check | Result |
|---|---|---|
| A | Timing (external SRT) | Drawn at 2 / 6 / 10 s (taller box for the two rows at 10 s); nothing at 0.5 / 4.5 / 13 s |
| B | Delay +1000 ms | Nothing at 1.5 s; line one at 2.5 and 4.5 s |
| C | The MKV's tracks | SRT; ASS with the sign at the top (box from y 84) and its yellow serif dialogue ([picture](mkv-ass-track.png)); PGS box 646x52 (canvas 980x90 scaled by 2/3, as expected); forced SRT |
| D | Which track opens | No languages: the forced track. `--sub-lang fr`: the ASS. `de,en`: the default English SRT. `off`: none. `5`: the auto-loaded file. `ja`, `--sub FILE.vtt`: as asked |
| E | Encodings | UTF-16 and Windows-1252 auto-detected. The Arabic file in "auto" shows wrong letters (Windows-1252); with `encoding=WINDOWS-1256` it shows Arabic, right to left ([picture](cp1256-arabic.png)). The broken file: "isn't a subtitle file FFmpeg can read" |
| F | Style | Size 80 bigger; yellow / bold; blue box ([picture](background-box.png)); height 25 % higher; another font; ASS dialogue in my style. 1280x900 window: in the picture by default (bottom row 801 < 809), in the bar with `use_black_bars` (891) |
| G | Seek | After a seek to 9.5 s, line three shows at 10 s for an external file, the MKV's SRT track and its PGS track. A track chosen while playing (J at ~1.6 s) shows its line that began at 1 s |
| H | VSR + frame generation | The same 552 pure-white text pixels on every captured frame (real and generated) as with frame generation off: the text is drawn after both, never scaled or warped |
| I | nitid-qt | External SRT at 2 / 6 / 10 s, the MKV's ASS and PGS tracks, the blue box: **identical, bit for bit** |
| J | Keys and subtitles.conf | Both apps: J cycles tracks, Y twice = shown again, `= = -` = +100 ms; subtitles.conf saved `delay_ms = 100` |
| K | Burn-in | A recording with "in recordings and the camera" has the line (424x39 at 1920x1080, the work size); `nitid-cli export --sub-track 2` burns the ASS in ([picture](export-ass.png)) |
| L | Pacing (defaults, 1920x1080, 12 s) | Off / external SRT / MKV ASS: 165.0 fps, 0 missed refreshes each |

## Found and fixed while testing

- **Lines that began before a seek didn't show (the video's own tracks).**
  - **Cause:** the video's demuxer restarts at a keyframe after the target, past those lines, so a line still on
    screen came back only with the next one.
  - **Fix:** after a seek, or when a track is chosen while playing, the engine reads that track again from 15 s
    before to 5 s after, in the background, with its own reader. Export waits for it.
  - **Replaces** the short re-seek of the video that choosing a track did at first.
- **The first box check looked like a failure.** The line sits over Sintel's own black bars, where the default
  dark box is invisible. The test now uses a blue box.
- **Notices in captures:** nitid draws its short notices ("subtitles: ...") into the window image at the top;
  nitid-qt's are QML, outside the picture. The comparisons leave out the top 60 rows.

## Found later (0.12, 2026-12-01)

- **The test files' folder was auto-loaded.** It was named `results/media/subs`, and "Subs" is a folder whose files
  Nitid loads for every video beside it. So every video in `results/media` (Sintel, the 540p test clips ...) also
  had these subtitle files, and the first one was shown.
- **Effect on this test:** none. Its references use `--sub-track off`, and each check chose its own track.
- **Effect on 0.11.0's release test:** its nitid-qt vs nitid picture had the same subtitle in both apps, and was
  still identical.
- **Fix:** the folder is now `results/media/subtitle-tests`.

## Not tested

- **Dialogs and drag and drop:** the file dialog and dropping a file on the window. Both call the same
  `load_subtitle` as `--sub`.
- **The panels by mouse:** they were checked in screenshots of the apps' own windows only. The controls call the
  same style setters as `--sub-style` and the keys.
- **The virtual camera with burn-in:** no v4l2loopback device was loaded, and the tests never ask for a password.
  The camera takes the same burnt-in frame as recordings.
- **VobSub and DVB picture subtitles:** no sample files. They take the same path as PGS (FFmpeg decodes them to
  rectangles).
