# Nitid on the AUR

| Package | What | Installs |
|---|---|---|
| `nitid` (pkgbase) → `libnitid`, `nitid`, `nitid-qt`, `nitid-cli` | Built from source on the user's machine (needs Arch's `cuda`, 5.4 GB) | `/usr`: the engine + DLSS module + DLSS 5 helper + setup scripts + headers / CMake package (`libnitid`); each player / the CLI with its menu entry (the others). Only `nitid-qt` pulls in Qt |
| `nitid-bin` | The release tarball, unchanged (what the release tests ran) | `/opt/nitid`, links in `/usr/bin`, menu entries in `/usr/share/applications`. Conflicts with the source packages |
| `nitid-vfx-runtime` | NVIDIA's VFX runtime, downloaded from NVIDIA (pypi.nvidia.com) | `/usr/lib/nitid/vfx`. Required: AI upscaling and frame generation need it |
| `nitid-dlss-runtime` | NVIDIA's DLSS runtime, downloaded from NVIDIA's DLSS SDK on GitHub | `/usr/lib/nitid/dlss`. Required (0.12.2+): DLSS upscaling and DLSS frame generation need it |

The runtimes are NVIDIA's software under NVIDIA's licenses: the recipes fetch them from NVIDIA at install, the
same way `nitid-setup-vfx` / `nitid-setup-dlss` do; nothing is redistributed. The DLSS 5 DLL is never packaged
(`nitid-setup-dlss5` imports a copy the user supplies).

## Files

| File | |
|---|---|
| `*/PKGBUILD` | The recipes. `pkgver` and the checksums of `nitid` / `nitid-bin` are filled in at release |
| [update.sh](update.sh) | Sets a recipe's version, the pinned NVIDIA SDK commits (from `packaging/linux/versions.env`), checksums, `.SRCINFO`; checks the runtime recipes against the setup scripts |
| [build-packages.sh](build-packages.sh) | Builds all of them and runs namcap (in `nitid-build:arch`) |
| [install-test.sh](install-test.sh) | Installs them into a clean Arch Linux with their dependencies and checks them, then removes them |
| [test.sh](test.sh) | Both steps in Docker, locally or in CI |
| [publish.sh](publish.sh) | Pushes `PKGBUILD` + `.SRCINFO` to the AUR (skips unchanged ones; raises `pkgrel` for a packaging fix) |

Publishing runs in [aur.yml](../../../.github/workflows/aur.yml) after every release ([docs/releasing.md](../../../docs/releasing.md#the-aur-packages)).
