# Nitid 0.12 tests

Tests of 0.12 (playback speed). One folder per test, each with `run.sh`, `NOTES.md` and the dated output.

| Step | Question | Result | Date | Notes |
|---|---|---|---|---|
| 01 | Playback speed 0.25x .. 4x in nitid and nitid-qt: clock, A/V sync, pitch, keys, slow motion, subtitles, seek, recording? | ✅ | 2026-12-01 | [01-speed](01-speed/NOTES.md): position = speed x time (within 0.1 s), A/V within 0.4 ms, 440 Hz stays 440 Hz at every speed, 165 fps and 0 missed refreshes, slow motion filled by frame generation |
