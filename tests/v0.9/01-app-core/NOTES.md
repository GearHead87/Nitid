# 0.9 step 1: Shared app core

- **Result:** ✅ **The player logic is now a shared library (`apps/core`), and `nitid` behaves exactly as before.**
  - **Same text:** `--help`, `--keys` (with and without a keys.conf with mistakes) and option errors are byte for byte
    the same as 0.8.0's, with the same exit codes.
  - **Same pictures:** Nitid's own window images are bit for bit the same: video only, on-screen controls with the
    settings and help panels, and the compare view.
  - **Same behaviour:** a scripted run with 19 keys (player and app actions, two presets, recording on / off,
    panels), a pause and a seek prints the same 106 lines (numbers masked), in the same order, at the same times.
- **Date:** 2026-11-29
- **How to run:** `tests/v0.9/01-app-core/run.sh` (needs a 0.8.0 `nitid` at `/tmp/nitid-baseline/nitid` or
  `$NITID_BASELINE`, built against the same libnitid; temporary `XDG_CONFIG_HOME`). Don't type while it runs.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

`apps/core` (static library `nitid_app_core`) holds everything of the player that is not drawing or window handling,
so `nitid` (Dear ImGui) and the coming `nitid-qt` (Qt Quick) share it:

- **[player.hpp](../../../apps/core/src/player.hpp): `Player`.**
  - **Owns the engine.** Creates it (prints the GPU and what it can do) and sets it up once the app has attached its
    output.
  - **Sources:** opening files, screen capture and PipeWire input; the error shown until the next file opens.
  - **Actions:** every key action that is not the app's own (pause, seeking, volume, upscaler / frame gen / DLSS 5
    controls, compare, presets, recording, camera, ...). The app's own actions (quit, file dialog, fullscreen, its
    panels) come back to the app through a hook.
  - **Recording and camera:** start / stop, the default recordings folder, notices when the engine ends one.
  - **Text:** notices, the window title, the terminal output (start, stats lines, final report).
  - **Test hooks:** `--capture-at`, `--test-seek`, `--test-key`, `--test-pause`, `--quit-after`, `--exit-at-end`.
  - **Use:** `create_engine` → attach the window → `configure_engine` → `start`; then per refresh `before_render`,
    `render_frame`, `after_render`; `finish` at the end.
- **[app_options.hpp](../../../apps/core/src/app_options.hpp):** the GUI apps' command line (`parse_app_options`), so
  `nitid-qt` takes exactly the same options.
- **Moved unchanged:** [key_bindings](../../../apps/core/src/key_bindings.hpp) (actions, keys.conf) and
  [stats_text](../../../apps/core/src/stats_text.hpp) (title, stats line, report).
- **`apps/nitid` now only has the ImGui app:** the SDL window and events, the file dialog, fullscreen, the overlay
  and the panels ([app.cpp](../../../apps/nitid/src/app.cpp): 570 → 250 lines; `main.cpp`: 148 → 23 lines).
- **Build:** `apps/nitid` pulls `apps/core` in (also in its standalone build). `scripts/bump-version.sh` updates the
  libnitid version `apps/core` asks for.

## Results

| Check | Result |
|---|---|
| `--help` (110 lines), `--keys`, `--keys` with keys.conf (3 warnings) | identical |
| `--upscale nope`, `--camera-size big`, `--test-key nocolon` | identical messages and exit codes (105, 2, 2) |
| Window image: video only | identical (bit for bit) |
| Window image: controls + settings and help panels | identical (bit for bit) |
| Window image: compare view (split 0.3, FSR) | identical (bit for bit) |
| Scripted run: terminal output, numbers masked | identical, 106 / 106 lines, 19 of 19 keys acted |
| Recording from that run | 244 / 243 frames, 1.51 / 1.52 s |
| Unit tests (ctest) | pass |

The recording is of a real-time window: a frame more or less is timing, not a change.

![The new build's window with the settings and help panels](controls-new-14.5.jpg)

## Notes

- **The first run of C showed a difference that was not the code.** In it, the new build stood still at 10.49 s for
  the first 6 s of the run and never printed "test pause". The engine's pause only changes through `set_paused()`,
  and no test key maps to pause, so the window was paused from outside: Nitid's window takes the keyboard focus
  when it opens, and a key press on the desktop (Space) reaches it. The test pause's "resume" step then un-paused
  it silently. Two more full runs, and every hook alone and in pairs, matched 0.8.0 exactly. The script now says
  not to type while it runs.
- **Test script mistakes fixed before the final run:** presets were saved with `nitid` instead of `nitid-cli`;
  `--test-key` takes SDL's key names (`,` and `.`, not `Comma` / `Period`, which only keys.conf accepts).
