# 0.13 step 4: resume where you left off

- **Result:** ✅ **Reopening a video continues where it was left in nitid and nitid-qt (also after a crash, from
  the last 5 s save); Home goes back to the start; finished videos and ones left in their first 10 s start from the
  beginning; `--start`, `--no-resume` and test runs behave as documented.** 19 checks pass.
- **Date:** 2026-12-11 (dev build 0.13.0; RTX 5080, KDE Wayland, 165 Hz)
- **How to run:** `tests/v0.13/04-resume/run.sh [bin dir]` (windows open; don't type; the positions go to a private
  `XDG_STATE_HOME`, the sound to a null sink). Runs without test options are what a user gets from the app menu; they
  are stopped with SIGTERM, which the players treat like closing the window.
- **Full output:** [output-2026-12-11.md](output-2026-12-11.md)

## How it works

- **Where:** `$XDG_STATE_HOME/nitid/resume` (`~/.local/state/nitid/resume`), one line per file: when, position,
  duration, the file's absolute path (symlinks resolved). Read and written whole on every change (written to a
  temporary file, then renamed over it), so two players at once don't undo each other's entries; at most 500 files,
  the oldest dropped.
- **When it is saved:** every 5 s while playing, when another file opens, and when the player quits.
- **Forgotten:** a position in the first 10 s, or in the last 15 s / 5 % (the credits): next time the file starts
  from the beginning.
- **On open:** the position is restored with a notice ("resuming at 12:34 (Home: from the start)"). `--start` wins
  for the file it was given for. `--no-resume` turns it off. Test runs (`--quit-after`, `--capture-at`,
  `--test-*`, `--exit-at-end`) neither read nor write positions unless `--resume` is given, so older tests still start
  at 0.

## Results

| | Check | Result |
|---|---|---|
| A | Left at ~25 s (SIGTERM), reopened, both players | ✅ saved 24.96 s; "Resuming at 0:24"; plays from there; Home at 1.5 s → back to 0 |
| B | A crash (SIGKILL 9 s after opening at 30 s) | ✅ the last periodic save is there (33–39 s) |
| C | Played to the end; left at ~6 s | ✅ both forgotten |
| D | A test run (`--quit-after`); the same with `--resume`; `--no-resume`; `--start 5` | ✅ from 0 and the entry left alone; from the saved position; from 0 and the entry left alone; from 5 |

## Found and fixed while testing

- **Resume was off unless `--resume` was given.** The option was one CLI11 flag pair, `--resume{1},--no-resume{0}`,
  and CLI11 sets such a flag's variable to its default (0) even when neither flag is given. It is now two plain flags.
  Tests 01–03 use test runs, where resume is off anyway; test 03's app-menu runs (A) were rerun with the fix: same
  results.

## Not tested

- Two players running at once on different files (each save reads the file first, so both entries stay).
- The 500-entry limit.
