# 0.8 step 2: Presets

- **Result:** ✅ **Named presets hold every setting.**
  - **Where:** `~/.config/nitid/presets/<name>.preset`, a readable `key = value` file.
  - **How to make and use them:** the player's settings panel, `nitid-cli presets`, and `--preset NAME` in `nitid` and `nitid-cli bench`.
  - **Options with a preset:** options given with `--preset` change only what they name.
  - **No regression:** moving the settings options into one shared piece changed no output. The five release-test jobs give 0.7.0's frames.
- **Date:** 2026-11-29
- **How to run:** `tests/v0.8/02-presets/run.sh` (uses a temporary `XDG_CONFIG_HOME`)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **libnitid:**
  - **Text format:** `settings_to_text()` / `settings_from_text()`, one `key = value` per line and `#` comment lines. Keys map one to
    one onto `Settings`, so a preset holds a setting even while it doesn't apply, e.g. the VSR quality while DLSS upscales.
    The DLSS 5 layers are `layer = ...` lines, the picture adjustments `adjust = ...`, and the LUT is `lut = <file>`. The compare view is not saved.
  - **Preset files:** `list_presets()`, `save_preset()` (written to a temp file and renamed: whole or nothing), `load_preset()` (over the
    defaults), `delete_preset()`, `valid_preset_name()`.
- **Shared options:** [apps/common/settings_options.hpp](../../../apps/common/settings_options.hpp). The settings options are defined once for the player,
  `bench`, `presets save` and the coming `export`. The settings are built as the app's defaults or `--preset`, then each option that
  was actually given.
- **Player:** a "Presets" section at the top of the settings panel: choose, Load, Delete, Defaults, a name field with "Save current" or
  "Overwrite". The folder is read again each time the panel opens.
- **`nitid-cli presets`:** `[list|show|save|delete] [NAME] [settings options]`.

## Results

| Check | Result |
|---|---|
| A. release-test jobs (VSR + FG, FSR + seek, DLSS + DLSS-G 4x, DLSS 5, two DLSS 5 layers) | all 5 identical to 0.7.0 |
| B. save / list / show / delete, errors (unknown preset, name with `/`) | as expected; clear messages, exit 1 |
| C. `--preset Test` vs the same options | identical frames |
| C. `--preset Test --adjust ...,saturation=0` | identical to those options given directly |
| D. `nitid --preset "Film look"` | VSR ultra, DLSS 5 cinematic 70%, picture colour, VFX high: as saved |
| D. `nitid --preset Nope` | `no preset "Nope" (...)`, exit 2 |

- **Bug found by the unit test.** In the first version, `#` anywhere started a comment, so a LUT file such as `film #2.cube` was cut short.
  Only lines that start with `#` are comments now. The round-trip test covers every setting, and spaces and `#` in file names.
- **Panel check.** The panel was checked in Nitid's own window image: [panel-presets.png](panel-presets.png).
