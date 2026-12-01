# Desktop integration

- `nitid.desktop`, `nitid-qt.desktop`: the app menu entries ("Open with" for video files). Their names match the
  programs' Wayland app id / X11 class (`nitid`: SDL app metadata, `nitid-qt`: Qt's desktop file name), so the
  desktop shows the right icon for their windows.
- Installed by CMake into `share/applications` (each app its own), so the release tarball and the Arch packages have
  them. Tarball users can copy them into `~/.local/share/applications` (the `Exec` lines expect the programs on
  `PATH`).
- `icons/`: the app icon, a low-resolution corner (2x2 pixels) grown into a sharp frame with the upscale arrow
  (chosen 2026-12-01). `nitid.svg` is the source; the PNGs (16 to 512 px) are rendered from it with
  `rsvg-convert -w N -h N icons/nitid.svg -o icons/NxN/nitid.png`. Installed into `share/icons/hicolor` as `nitid`
  and as `nitid-qt` (the same picture under two names, so split packages don't share a file).
