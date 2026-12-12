Nitid for Linux (x86_64)
=======================

AI upscaling and frame generation for video, on NVIDIA RTX GPUs.

Requirements
  - NVIDIA RTX GPU (frame generation: RTX 40 or 50 series) and a recent proprietary NVIDIA driver (tested: 620.73)
  - A 64-bit Linux with glibc 2.38+ and libstdc++ from GCC 13+ (Ubuntu 24.04+, Debian 13+, Fedora 39+, Arch, ...)
  - The Vulkan loader (package vulkan-icd-loader / libvulkan1) and zlib
  - For nitid-qt (the player with a Qt interface; Qt itself is included): fontconfig, freetype, xkbcommon and the
    Wayland client libraries; on an X11 session also the xcb libraries (libxcb-cursor0 etc.); all standard on desktops
  - For sound and screen capture: PipeWire, and for screen capture the desktop portal (xdg-desktop-portal with
    your desktop's backend, e.g. -kde or -gnome) and D-Bus; standard on current Wayland desktops
  - Optional: ffmpeg on PATH (only for `nitid-cli bench -o` video output; export and recording don't need it)
  - Optional, for the virtual camera: v4l2loopback (package v4l2loopback-dkms; v4l2loopback-utils too if OBS
    also uses it). F10 loads it when needed: your desktop asks for your password (polkit; Nitid never sees it).
    By hand: sudo modprobe v4l2loopback devices=1 exclusive_caps=1 card_label="Nitid Camera"

Start
  1. Extract this folder anywhere, e.g.  tar -xzf nitid-*-linux-x86_64.tar.gz
  2. Install NVIDIA's VFX runtime once (about 450 MB download, NVIDIA's license):
       ./bin/nitid-setup-vfx
     Optional, for DLSS upscaling and DLSS frame generation (67 MB, NVIDIA's license):
       ./bin/nitid-setup-dlss
     Optional, for DLSS 5 (neural rendering; needs Proton in Steam and an nvngx_dlssnr.dll you supply):
       ./bin/nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll
  3. Check what Nitid sees:
       ./bin/nitid-cli info
  4. Play a video:
       ./bin/nitid video.mp4        (or start ./bin/nitid and open / drop a file in the window)
     or the same player with a desktop-style (Qt Quick) interface; same options, keys and presets:
       ./bin/nitid-qt video.mp4
     or enhance a screen or window (the desktop asks which one, every time; W or "Change..." picks another):
       ./bin/nitid --capture-screen
  5. Save the result as a video file (NVENC; the sound is copied):
       ./bin/nitid-cli export video.mp4 -o out.mkv --upscale ultra --size 3840x2160
     or press F9 while playing (recordings go to ~/Videos/Nitid). Use it as a webcam: ./bin/nitid --camera (F10)

In the player, move the mouse for the controls (seek bar, volume, Settings and Stats panels); F1 lists the keys.
Space pause, Left/Right seek, Up/Down volume, M mute, V upscaler (VSR / DLSS / FSR 1 / NIS / off), G frame gen,
D frame gen VFX / DLSS, 0 2 3 4 6 frames per source frame, E DLSS 5, N DLSS 5 style, [ ] DLSS 5 intensity (DLSS 5 layers and their controls: Settings panel or --enhance-layer),
X compare original | Nitid, L live mode, K next preset, F9 record, F10 virtual camera, P settings, I stats,
Tab hide controls, F or double-click fullscreen, Esc quit.
Change the keys in ~/.config/nitid/keys.conf (./bin/nitid --keys prints them). Presets: Settings panel, or
./bin/nitid-cli presets; start with one: ./bin/nitid --preset NAME video.mp4
All options: ./bin/nitid --help   and   ./bin/nitid-cli --help

Files
  bin/            nitid (player), nitid-qt (the player with a Qt Quick interface), nitid-cli (info, export,
                  camera, presets, bench), nitid-setup-vfx, nitid-setup-dlss, nitid-setup-dlss5; qt.conf (for nitid-qt)
  lib/            libnitid, its DLSS module (libnitid-dlss.so), the DLSS 5 helper (nitid/dlss5, a Windows
                  program run under Proton), the bundled FFmpeg, SDL3 and Qt libraries; lib/qt6: Qt's plugins and QML
                  modules
  share/applications  app menu entries (copy into ~/.local/share/applications; they expect bin/ on PATH)
  share/doc/nitid LICENSE (Nitid: MIT), CHANGELOG.md, README.md, user-guide.md, THIRD-PARTY-NOTICES.md, licenses/ (the others')

Source, issues and releases: https://github.com/GearHead87/Nitid
