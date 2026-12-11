# Nitid 0.13 tests

Tests of 0.13 (everyday player features: sound tracks, chapters, playlist, resume). One folder per test, each with
`run.sh`, `NOTES.md` and the dated output. Test media: `make-media.sh` (made with FFmpeg, nothing downloaded);
`tones.py` lists the tones heard in a recording of a test's null sink.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Choosing the sound track: at start, while playing, for the next file, in exports and recordings? | ✅ | 2026-12-11 | [01-audio-tracks](01-audio-tracks/NOTES.md): `--audio-track` and key A in both players (440 / 880 / 660 Hz heard as chosen, A/V in sync), the language kept for the next file, exports and recordings copy the chosen track with its language tag |
| 02 | Chapters: read from the file, ' / ; keys, seek bar marks, the list in the Playlist panel? | ✅ | 2026-12-11 | [02-chapters](02-chapters/NOTES.md): both players land on the expected chapter for every press (next, last, this one's start, the one before), marks at 6 / 12 / 18 s, the list highlights the current chapter |
