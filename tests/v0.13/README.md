# Nitid 0.13 tests

Tests of 0.13 (everyday player features: sound tracks, chapters, playlist, resume). One folder per test, each with
`run.sh`, `NOTES.md` and the dated output. Test media: `make-media.sh` (made with FFmpeg, nothing downloaded);
`tones.py` lists the tones heard in a recording of a test's null sink.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Choosing the sound track: at start, while playing, for the next file, in exports and recordings? | ✅ | 2026-12-11 | [01-audio-tracks](01-audio-tracks/NOTES.md): `--audio-track` and key A in both players (440 / 880 / 660 Hz heard as chosen, A/V in sync), the language kept for the next file, exports and recordings copy the chosen track with its language tag |
| 02 | Chapters: read from the file, ' / ; keys, seek bar marks, the list in the Playlist panel? | ✅ | 2026-12-11 | [02-chapters](02-chapters/NOTES.md): both players land on the expected chapter for every press (next, last, this one's start, the one before), marks at 6 / 12 / 18 s, the list highlights the current chapter |
| 03 | The playlist: the video's folder in episode order, files on the command line, the next file by itself, F7 / F8, `--no-folder`, `--no-next`? | ✅ | 2026-12-11 | [03-playlist](03-playlist/NOTES.md): Episode 1 → 2 → 10 played by themselves in both players (tones 300 → 500 → 700 Hz), the order given on the command line kept, F7 / F8 move through the list, buttons and panel shown |
| 04 | Resume where you left off: after closing, after a crash, Home to the start, forgotten when finished, `--start` / `--no-resume` / test runs? | ✅ | 2026-12-11 | [04-resume](04-resume/NOTES.md): both players continue at the saved position with a notice; the 5 s saves survive a SIGKILL; finished or barely-started files start at 0; found and fixed: resume was off without `--resume` (CLI11 flag default) |
