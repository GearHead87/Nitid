# How we work on Nitid

This is how a feature or a fix goes from idea to release. It is a guideline, not a checklist for one change: follow
it the same way every time, so the result does not depend on who (or which session) does the work. Building is in
[building.md](building.md), the release machinery in [releasing.md](releasing.md), the code in
[architecture.md](architecture.md).

## 1. Before starting

- Read [PLAN.md](../PLAN.md): the status, what is left over, and what was decided. Work only on what was asked;
  write other ideas into PLAN.md instead of starting them.
- Start from an up-to-date `main` (`git pull`). If earlier work is still uncommitted, finish and commit it first,
  so each commit holds only one step. Check that the build passes its unit tests.
- Split the work into steps that can each be tested on their own.

## 2. Building it

- Engine work goes in libnitid; anything both players share goes in the shared app core; then both players
  (`nitid` and `nitid-qt`) get the feature, with the same keys, options and terminal messages.
- Every user-visible thing has a command-line way to reach it (an option or a test option), so it can be tested
  without a person at the keyboard.
- Keep old behaviour working: existing options, test options and older tests must still give the same results.
- Messages to the user are plain sentences; failures say what happened and what to do.
- Add unit tests (`ctest`) for logic that needs no GPU or window.

## 3. Testing it locally

Every step gets its own test folder: `tests/vX.Y/NN-short-name/` with

| File | What |
|---|---|
| `run.sh [bin dir]` | Runs the test; defaults to the developer build, or takes the tarball's `bin/` |
| `NOTES.md` | Result line first (✅ / ❌), date and machine, how to run it, how it works, a results table, what was found and fixed, what was **not** tested |
| `output-YYYY-MM-DD.md` | The full dated output of the run |

The version's `tests/vX.Y/README.md` lists its tests; shared helpers and the script that makes the test media live
next to it.

Rules for every test:

- **Media:** use the saved clips in `results/media/` (git-ignored; `scripts/fetch-media.sh`), or make small
  synthetic clips with a script (`make-media.sh`) whose content makes the check easy (colours, tones, known lengths,
  chapters, tracks). Never commit media.
- **Check, don't eyeball:** compare logs, positions, frame hashes, measured tones; a run passes or fails by itself.
  Pictures are only for things a person must look at, and come from Nitid's own window capture (`--capture-at`),
  **never a desktop screenshot**.
- **Real use, not only test options:** also run the app the way a user starts it (no test options, stopped like
  closing the window), in both players.
- **Isolated:** private `XDG_CONFIG_HOME` / `XDG_STATE_HOME`; sound goes to a private null sink, never the
  speakers; no sudo and no password prompts.
- **Message boxes** (a player that can't start, 0.14.1): test them on a private `kwin_wayland --virtual --socket
  <name>` with `DISPLAY` unset, never on the desktop, and read the text from zenity's command line
  (tests/v0.14/03).
- **A quiet GPU:** check with `nvidia-smi` that no game is running before GPU or window tests; don't type while
  windows are open.
- **Noisy numbers** (missed refreshes, timing): rerun, and run the previous release interleaved with the new build
  before calling anything a regression.
- When a test finds a bug: fix it, rerun everything it could affect, and write it under "Found and fixed".

## 4. Committing

- Commit and push each step as soon as its test passes, with its test folder, as GearHead87; commits and tags are
  GPG-signed; no co-author lines.
- The message says what changed and what the test showed (`tests/vX.Y/NN: <what>: all pass; fix: <what>`).
- Never commit SDKs, NVIDIA runtimes or DLLs, keys, or anything from `results/`.
- Before calling the work done, bring the docs up to date: CHANGELOG (Added / Changed / Fixed), README (features,
  usage, keys), PLAN.md (status), and architecture.md / building.md if they changed.

## 5. Releasing

Patch versions for fixes, minor versions for features. In order, each step passing before the next:

1. `scripts/bump-version.sh X.Y.Z`, then write the CHANGELOG section.
2. Push and wait for CI (both builds) to pass on `main`.
3. Build the tarball in Docker: `packaging/linux/docker-build.sh` (the same build CI makes).
4. Release test on the tarball: `tests/release/01-linux-tarball/run.sh`; frames must match the developer build.
   Add the dated output and a NOTES section.
5. The new version's tests again, on the tarball's programs (`run.sh <tarball>/bin`).
6. The AUR package test on the tarball (build, namcap, clean install, GPU part).
7. `scripts/check-version.sh`, then a signed tag `vX.Y.Z` pushed; the release workflow builds, publishes the
   GitHub release and the AUR packages.
8. Check the result: the GitHub release has its files and notes, and the AUR git has the new version (its search
   catches up later). Record it in the AUR test's NOTES.

Distribution is GitHub releases and the AUR only, unless a new channel is asked for.
