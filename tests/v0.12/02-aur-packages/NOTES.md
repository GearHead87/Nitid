# 0.12 step 2: the AUR packages

- **Result:** ✅ **All four recipes build, install into a clean Arch Linux, and play on the GPU from the packaged
  files.**
  - **Source build:** `nitid` makes four packages: `libnitid`, `nitid`, `nitid-qt`, `nitid-cli`.
  - **`nitid-bin`:** the release tarball, installed in `/opt/nitid`.
  - **NVIDIA's runtimes:** `nitid-vfx-runtime` and `nitid-dlss-runtime`, downloaded from NVIDIA at install.
- **Date:** 2026-12-01 (RTX 5080, KDE Wayland). First run: the sources at 79f0cce (0.12.0 plus the packaging
  preparation), before the icon. 0.12.1 reruns it with the icon before release.
- **How to run:** `tests/v0.12/02-aur-packages/run.sh [tarball]`. Docker only: nothing is installed on this machine and
  no password is asked. `--gpu-only` repeats step 3 with the last packages.
- **Full output:** [output-2026-12-01.md](output-2026-12-01.md) (first run),
  [output-2026-12-01-v0.12.1.md](output-2026-12-01-v0.12.1.md) (0.12.1 before release: the same checks pass, every
  program reports 0.12.1, and both installs have the 18 icon files: `nitid` and `nitid-qt` at 9 sizes),
  [output-2026-12-02-v0.12.2.md](output-2026-12-02-v0.12.2.md) (0.12.2 before release: `nitid-bin` and `libnitid`
  now depend on `nitid-dlss-runtime`, checked by the install test; everything else as before)

## What it does

1. **Builds the packages** in `nitid-build:arch` from a source archive of HEAD and a tarball built from HEAD (never
   `out/`), the same way the release workflow does (`packaging/arch/aur/test.sh`). It also runs namcap.
2. **Installs them into a clean `archlinux:latest`** with their dependencies from Arch's repositories:
   - Every program reports the version and starts (`--help`).
   - No library is missing.
   - The menu entries pass `desktop-file-validate`.
   - The licenses are installed.
   - The runtimes are in `/usr/lib/nitid`.
   - `nitid-cli` doesn't pull in Qt.
   - Then the source packages are removed and `nitid-bin` is installed, checked and removed the same way.
3. **Runs the packaged files on this GPU**, unpacked into a temporary folder. The user's own runtimes in
   `~/.local/share/nitid` are hidden, so only the packaged ones can be found.
   - `nitid-cli info`.
   - Two 3 s exports to 1920x1080: VSR ultra with VFX frame generation, and DLSS with DLSS frame generation.
   - Each player plays for 5 s.

## Results

| Check | Source packages | nitid-bin |
|---|---|---|
| Build + namcap | ✅ (findings below) | ✅ |
| Clean install: versions, `--help`, libraries, menu entries, licenses, removal | ✅ 0.12.0 | ✅ 0.12.0 (`/usr/bin/nitid` → `/opt/nitid/bin/nitid`) |
| VFX runtime found | ✅ `usr/lib/nitid/vfx` (next to libnitid) | ✅ (`NITID_VFX_DIR`, see below) |
| DLSS runtime found | ✅ `usr/lib/nitid/dlss` | ✅ |
| Export VSR ultra + VFX frame gen x2 | ✅ 1920x1080, 48 fps, 144 frames | ✅ same |
| Export DLSS + DLSS frame gen x2 | ✅ 1920x1080, 48 fps, 144 frames | ✅ same |
| nitid / nitid-qt play 5 s | ✅ / ✅ | ✅ / ✅ |

Clean install: the runtimes are 578 MB (VFX) and 64 MB (DLSS).

## Found and fixed while testing

- **`build()` failed:** Arch's `/etc/profile.d/cuda.sh` calls `append_path`, a helper from `/etc/profile`, so a PKGBUILD
  can't source it. The recipe now sets CUDA's path itself and reads only `NVCC_CCBIN` (the compiler nvcc supports)
  from that file.
- **namcap:**
  - Arch has split `gcc-libs` into `libgcc` and `libstdc++`, so the recipes depend on those.
  - `bash` was missing: the setup scripts need it.
  - `libnitid` was left with an empty `usr/share/applications` folder.
  - `nitid-vfx-runtime` was missing from the source recipe's makedepends: a split package's runtime dependencies
    must be listed there.
- **The install test was too strict.** NVIDIA's `libVideoFX.so` finds its neighbour libraries only because Nitid
  loads them in order from their folder, so a plain `ldd` reports them missing. The check now looks in that folder,
  as Nitid does.
- **Files left over:** a failed build left root-owned files in the output, which the next run couldn't remove. The
  build script now hands them back on exit.
- **The Arch build image** was older than 0.12 (it had no SoundTouch). It was rebuilt with the packaging tools:
  namcap, pacman-contrib, nvidia-utils (only linked against; there's no GPU in Docker) and qt6-wayland.

## namcap findings left as they are

- **`nitid-bin`:** "ELF files outside of a valid path (opt/)". Normal for a prebuilt package in `/opt`.
- **`nitid-vfx-runtime`:** "Insecure RPATH" in NVIDIA's `libNVCVImage.so`: `/usr/local/cuda-12.8/...:` with an empty
  entry, which means the current folder.
  - This is in NVIDIA's own file. It's the same with `nitid-setup-vfx`, and NVIDIA's files are kept unchanged.
  - Nitid loads NVIDIA's libraries itself, by full path from their folder, before they need each other.
- **`nitid-debug`:** the build-id links point into the other split packages. Normal for a split package's single
  debug package.
- **"Dependency may not be needed":**
  - `libpipewire` and `dbus`: libnitid loads them at run time (screen capture), so namcap can't see them.
  - `nitid-vfx-runtime` and `hicolor-icon-theme`: needed at run time, and for the icons.
  - `qt6-wayland`: needed for Wayland windows.
- **Many "unused shared library" warnings** in NVIDIA's libraries.

## After publishing (0.12.1, 2026-12-01)

- **Published:** the release workflow built, tested and pushed all four recipes (aur.yml). The AUR's pages showed
  them at once; its search API (which `yay` uses) listed them about a minute later. Packages listed:
  `nitid-bin`, `nitid`, `libnitid`, `nitid-qt`, `nitid-cli`, `nitid-vfx-runtime`, `nitid-dlss-runtime`, all 0.12.1-1
  (runtimes: their own versions), maintainer GearHead87.
- **Installed like a user would**, in a clean `archlinux:latest`: install `yay`, then
  `yay -S nitid-bin nitid-dlss-runtime`.
  - `yay` built and installed `nitid-vfx-runtime` by itself, as a dependency.
  - All three programs report 0.12.1.
  - The menu entries and icons are in `/usr/share`, and the runtimes in `/usr/lib/nitid`.

- **0.12.2 (2026-12-02):** the release workflow published `nitid` and `nitid-bin` 0.12.2-1. The runtime recipes
  were unchanged, so they were skipped. The AUR's git and search API show `nitid-bin` and `libnitid` depending on
  `nitid-vfx-runtime` and `nitid-dlss-runtime`. Its cached web view showed 0.12.1 for a few minutes after the push.

- **0.13.0 (2026-12-11), before release:** [output](output-2026-12-11-v0.13.0.md). All four recipes build with the
  same namcap counts as 0.12.2; the clean install reports 0.13.0 for all three programs; both exports and both
  players work from the packaged files on the GPU.
- **0.13.0 published (2026-12-11):** release run 48828388763, every job passed (AUR: build, test, publish). The AUR's
  git shows `nitid-bin` and `nitid` at 0.13.0-1; its search API still showed 0.12.2-1 right after (it lags, as
  before).
- **0.14.0 (2026-12-12), before release:** [output](output-2026-12-12-v0.14.0.md). All four recipes build with the
  same namcap counts as 0.13.0 (2 / 112, 0 / 9, 1 / 72, 5 / 14); the source build finds `dbus-1` for the app core's
  media controls (already a dependency); the clean install reports 0.14.0; both exports and both players work from
  the packaged files on the GPU. New in the log: "libfakeroot internal error: payload not recognized!" while
  packaging the two runtime recipes and `nitid-bin` (makepkg goes on and the packages are complete: they install and
  pass the checks); it comes from the Arch container's fakeroot, not from the recipes.
- **0.14.0 published (2026-12-12):** release run 48954808004, every job passed (AUR: build, test, publish). The AUR's
  git shows `nitid-bin` and `nitid` at 0.14.0-1; its web page still showed 0.13.0-1 right after (it lags, as before).
- **0.14.1 (2026-12-15), before release:** [output](output-2026-12-15-v0.14.1.md). All four recipes build with the
  same namcap counts as 0.14.0 (2 / 112, 0 / 9, 1 / 72, 5 / 14); the clean install reports 0.14.1; both exports and
  both players work from the packaged files on the GPU.
- **0.14.1 published (2026-12-15):** release run 49595168970, every job passed (AUR: build, test, publish). The AUR's
  git shows `nitid-bin` and `nitid` at 0.14.1-1.

## Not tested

- **The real `/usr/lib/nitid` search for `nitid-bin`.** On this machine the packages are only unpacked into a
  temporary folder, because installing needs a password. So `nitid-bin` found the runtimes through `NITID_VFX_DIR` /
  `NITID_DLSS_DIR`. In the clean container the files are in `/usr/lib/nitid`, and the code checks that folder for
  any install location (`vfx_api.cpp`, `dlss/runtime.cpp`).
