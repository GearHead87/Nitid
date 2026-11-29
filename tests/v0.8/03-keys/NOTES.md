# 0.8 step 3: Configurable keys

- **Result:** ✅ **Every player key can be changed in `~/.config/nitid/keys.conf`.**
  - **Format:** `action = key`, `action = key, key2`, or `action = none`. Actions not listed keep their defaults.
  - **Help:** the help panel (F1) and the list printed at start show the keys in use.
  - **`nitid --keys`:** prints the current keys in the file's own form, ready to copy.
  - **New action:** `next-preset` (K) goes through the saved presets.
- **Date:** 2026-11-29
- **How to run:** `tests/v0.8/03-keys/run.sh` (temporary `XDG_CONFIG_HOME`; keys are pressed with `--test-key`)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **[key_bindings.hpp](../../../apps/core/src/key_bindings.hpp)** (in `apps/nitid/src` in 0.8, moved to the shared app core in 0.9):
  - **Actions:** every action has a name, a help text and up to two default keys.
  - **Key map:** `KeyMap` holds the keys in use. It reads keys.conf with SDL's key names (A, Space, Left, F11, PageUp, [ ...; `Comma` for ,).
- **Mistakes in the file:** a line with an unknown action or key changes nothing and gives a warning, printed at start. A key given to a
  second action moves to it, also with a warning.
- **Next preset:** loads the next saved preset in name order and shows "preset: NAME" on screen for 2.5 s (a new on-screen notice,
  also used by recording in step 5).
- **Not done:** keys with modifiers (Ctrl / Alt) and the gamepad (postponed by the user).

## Results

| Check | Result |
|---|---|
| A. `nitid --keys` | all 39 actions with their default keys |
| B. keys.conf: `frame-gen = A`, `upscaler = U, V`, `fullscreen = none`, `next-preset = R` | applied; R moved from reset-stats (warning: "R was reset-stats, now next-preset") |
| B. `glow = Z`, `mute = Hyper` | warnings "unknown action", "unknown key"; mute keeps M |
| C. pressing A at 1 s | frame generation off |
| C. pressing G at 1 s | nothing (G is no longer bound) |
| D. R at 1, 2.5 and 4 s with presets "A fast" and "B film" | A fast → B film → A fast; the final settings are A fast's (FSR 1, frame gen off) |
| E. help panel | shows U / V, A, R and no fullscreen key: [help-panel.png](help-panel.png) |
