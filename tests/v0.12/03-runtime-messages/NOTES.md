# 0.12 step 3 (0.12.2): where Nitid finds NVIDIA's runtimes

- **Why:** with the AUR's `nitid-bin` installed, DLSS worked from a terminal but not from the app menu. The only DLSS
  copy was the repo's developer one, reached through `NITID_DLSS_DIR` in `~/.bashrc`, and the app menu never reads
  `~/.bashrc`. Nitid's message only said "run nitid-setup-dlss", and `nitid-cli info` didn't say which copy it used.
- **Result:** ✅ **In all five situations Nitid finds the right copy, says where and why, and when nothing is
  installed it names the AUR package and the setup script and lists the folders it searched.**
- **Date:** 2026-12-02 (RTX 5080, KDE Wayland), the 0.12.2 release tarball built from the 0.12.2 sources.
- **How to run:** `tests/v0.12/03-runtime-messages/run.sh [tarball]`. Needs the AUR runtimes installed
  (`/usr/lib/nitid`). Nothing is installed and no password is asked.
- **Full output:** [output-2026-12-02.md](output-2026-12-02.md)

## What changed in 0.12.2

- **`nitid-cli info`** prints `from <folder> (why)` under VFX and DLSS. The reasons are "installed for all users",
  "your user's copy, from nitid-setup-…", "next to Nitid", "set by NITID_…" and "developer build". For DLSS 5 it
  prints the DLL and the helper.
- **Missing runtime:** "NVIDIA's DLSS runtime is not installed: install nitid-dlss-runtime (Arch Linux: AUR) or run
  nitid-setup-dlss. Searched: …". VFX is the same. DLSS 5 says to run `nitid-setup-dlss5` with your own copy.
- **`NITID_VFX_DIR` means only that folder**, like `NITID_DLSS_DIR` already did. Before, an empty or wrong folder
  was silently skipped.
- **The players** show these messages as wrapped tooltips on the upscaler, frame generation and DLSS 5 choices.
- **The AUR:** `nitid-bin` and `nitid` (libnitid) depend on `nitid-dlss-runtime`, as they already did on
  `nitid-vfx-runtime`.

## What it does

The release tarball, unpacked to a temporary folder, runs `nitid-cli info` in five situations:

| # | Situation | Expected | Result |
|---|---|---|---|
| 1 | Started like the app menu: `systemd-run --user`, the environment KDE starts programs with (no `~/.bashrc`) | VFX and DLSS from `/usr/lib/nitid` ("installed for all users"); a 2 s export with DLSS + DLSS frame generation works | ✅ no `NITID_*` variables; both from `/usr/lib/nitid`; export 1920x1080, 96 frames |
| 2 | A per-user copy too (as `nitid-setup-vfx` / `-dlss` install) | The per-user copy wins | ✅ "your user's copy, from nitid-setup-vfx / -dlss" |
| 3 | `NITID_VFX_DIR` / `NITID_DLSS_DIR` set (like the old `~/.bashrc`) | "set by NITID_…" | ✅ |
| 4 | Those variables point at an empty folder | Only that folder, and how to undo it | ✅ "… (set by NITID_VFX_DIR; unset it to search the usual places)", the same for DLSS |
| 5 | A fresh PC: `/usr/lib/nitid` hidden with bubblewrap (no root), nothing in `XDG_DATA_HOME` | The AUR package, the setup script, the folders searched; DLSS 5: how to add the DLL | ✅ all three runtimes |

## Also checked

- **The AUR packages** (tests/v0.12/02, [its 0.12.2 output](../02-aur-packages/output-2026-12-02-v0.12.2.md)):
  all four build. In a clean Arch Linux, `nitid-bin` and `libnitid` depend on `nitid-vfx-runtime` and
  `nitid-dlss-runtime` (a new check in `install-test.sh`). From the packaged files, both exports and both players
  work on the GPU. The only new namcap note is "nitid-dlss-runtime may not be needed": Nitid loads it at run time,
  as with the VFX runtime.
- **The developer's PC:** the `NITID_VFX_DIR` / `NITID_DLSS_DIR` lines were removed from `~/.bashrc` (backup:
  `~/.bashrc.backup-2026-12-02`). From a new terminal, the installed Nitid and developer builds use `/usr/lib/nitid`.
  Developer builds still fall back to the repo's copies (`developer build`) when nothing else is installed.

## Not tested

- **The tooltips are not checked visually.** The players show the same text as `info`, and both players were built.
