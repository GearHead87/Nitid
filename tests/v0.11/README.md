# Nitid 0.11 tests

Tests of 0.11 (subtitles). One folder per test, each with `run.sh`, `NOTES.md` and the dated output. Test files:
[make-media.sh](make-media.sh) (into `results/media/subtitle-tests/`; PGS made by [make_sup.py](make_sup.py)).

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Subtitles in nitid and nitid-qt: tracks, files, encodings, timing, style, seek, frame generation, burn-in, keys? | ✅ | 2026-11-30 | [01-subtitles](01-subtitles/NOTES.md): right lines at the right times; same text pixels on generated frames; nitid-qt bit for bit = nitid; 0 missed refreshes; fixed: lines begun before a seek (video's own tracks) |
