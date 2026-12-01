# Nitid

**Nitid** (adjective): bright, shining, clear.

From the Latin *nitidus*, "shining, gleaming, polished", from *nitere*, "to shine".

AI upscaling and AI frame generation for video and screen capture on Linux, with NVIDIA RTX GPUs (NVIDIA VFX
Video Super Resolution and Video Frame Generation, and NVIDIA DLSS upscaling and frame generation up to 6x),
paced to your display's refresh rate. Optional: DLSS 5 neural rendering through Proton, up to 4 layers with their own controls.
Export and record the result with NVENC, use it as a virtual webcam, adjust the picture (sharpening, FXAA, colour,
3D LUTs), change the playback speed (0.25× to 4×, the sound keeps its pitch), show subtitles (the video's own tracks or SRT / ASS / WebVTT / PGS files, drawn sharp at your display's
resolution after upscaling and frame generation), and keep your settings as presets. Two players with the same features: `nitid` (a light on-screen
overlay) and `nitid-qt` (a desktop-style Qt Quick interface); plus `nitid-cli` for export, the virtual camera and
benchmarks.

## Install (Linux x86_64)

**Arch Linux and Arch-based (CachyOS, EndeavourOS, Manjaro):** from the AUR, `yay -S nitid-bin` (prebuilt, the same
files as the release) or `yay -S nitid` (built on your machine; needs Arch's `cuda`, a 5.4 GB package). NVIDIA's VFX
runtime comes with them (`nitid-vfx-runtime`); for DLSS add `yay -S nitid-dlss-runtime`. Then start Nitid from the
app menu, or `nitid video.mp4`.

**Any distro (tarball):**

1. Download `nitid-X.Y.Z-linux-x86_64.tar.gz` from [Releases](https://github.com/GearHead87/Nitid/releases)
   and extract it anywhere.
2. Install NVIDIA's VFX runtime once (about 450 MB, NVIDIA's license): `bin/nitid-setup-vfx`.
   Optional, for DLSS: `bin/nitid-setup-dlss` (67 MB, NVIDIA's license).
   Optional, for DLSS 5: `bin/nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll` (a copy you supply; needs Proton in
   Steam), then `bin/nitid --enhance dlss5 video.mp4` or the `E` key.
3. `bin/nitid-cli info` shows what Nitid sees; `bin/nitid video.mp4` plays a video; `bin/nitid --capture-screen`
   enhances a screen or window.
4. Save the result: `bin/nitid-cli export video.mp4 -o out.mkv --upscale ultra --size 3840x2160`, or press F9 while
   playing. Subtitles: `T` (or the Subtitles button) opens their panel; `J` changes the track; drop a subtitle file
   on the window, or `bin/nitid video.mkv --sub video.srt`. As a webcam: F10 or `bin/nitid --camera` (needs v4l2loopback installed; if it isn't loaded, your desktop asks for
   your password to load it).

Needs an NVIDIA RTX GPU (frame generation: RTX 40/50) with the proprietary driver, the Vulkan loader, and
glibc 2.38+ (Ubuntu 24.04+, Debian 13+, Fedora 39+, Arch).

## Documents

- [CHANGELOG.md](CHANGELOG.md): what each version changed
- [docs/building.md](docs/building.md): building from source, running
- [docs/releasing.md](docs/releasing.md): how releases are built and published
- [docs/architecture.md](docs/architecture.md): how the engine works
- [PLAN.md](PLAN.md): the plan and findings; tests in [tests/](tests/) and [tools/spikes/](tools/spikes/)

## License

Nitid is under the [MIT license](LICENSE). The release tarball also contains other projects' libraries under their
own licenses ([THIRD-PARTY-NOTICES.md](packaging/linux/THIRD-PARTY-NOTICES.md)). NVIDIA's VFX and DLSS runtimes
are NVIDIA software under NVIDIA's licenses: Nitid doesn't include them, the setup scripts download them from NVIDIA.
