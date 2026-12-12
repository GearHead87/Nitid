<p align="center">
  <img src="packaging/desktop/icons/nitid.svg" width="128" height="128" alt="Nitid icon">
</p>

<h1 align="center">Nitid</h1>

<p align="center">
  Watch any video sharper and smoother: AI upscaling and frame generation on Linux with NVIDIA RTX.<br>
  <a href="https://github.com/GearHead87/Nitid/releases/latest">Download</a> ·
  <a href="https://aur.archlinux.org/packages/nitid-bin">AUR</a> ·
  <a href="CHANGELOG.md">What's new</a>
</p>

## The name and the icon

**Nitid** (adjective): bright, shining, clear. From the Latin *nitidus*, "shining, gleaming, polished", from *nitere*,
"to shine"; in Spanish and Catalan, *nítido* / *nítid* still means sharp and clear. That is what Nitid does to a
picture.

**The icon** shows the same idea. In the corner of a frame are four big, blurry pixels: a low-resolution picture. The
arrow grows it into the full, crisp frame: the upscaled picture. Orange stands for the warmth and light the name
talks about. Its file is [packaging/desktop/icons/nitid.svg](packaging/desktop/icons/nitid.svg); both players use it
(as `nitid` and `nitid-qt` in your icon theme).

## What it does

- **AI upscaling:** a 480p, 720p or 1080p video shown sharp at your screen's resolution. Choose NVIDIA VSR (AI),
  NVIDIA DLSS (AI), AMD FSR 1 or NVIDIA NIS.
- **AI frame generation:** a 24 or 30 fps video played smoothly, up to one new picture for every refresh of your
  display (60, 144, 165 Hz ...). Choose NVIDIA VFX frame generation or DLSS frame generation (2x to 6x).
- **Any video file** (MP4, MKV, WebM, MOV, AVI ... decoded on the GPU), or **a screen or window** of your desktop
  (screen capture, for games, streams and other apps).
- **Compare:** the original and Nitid's picture side by side, with a line you can drag.
- **Picture adjustments:** sharpening, anti-aliasing (FXAA), brightness, contrast, saturation, colour LUTs.
- **DLSS 5 neural rendering** (optional, through Steam's Proton): up to 4 layers with their own style and intensity.
- **Subtitles:** the video's own tracks or SRT / ASS / WebVTT / PGS files, drawn sharp at your screen's resolution
  after upscaling. Font, size, colours, position and timing are yours to set.
- **Playback speed:** 0.25x to 4x; the sound keeps its pitch, and slow motion stays smooth.
- **A player for every day:** the other videos in the folder play next, in episode order; each video continues where
  you left it; choose the sound track (language, commentary); jump between chapters; control it from the desktop's
  media controls and your headphones.
- **Keep the result:** export a file with the GPU's encoder (NVENC: HEVC, H.264, AV1), record while you watch, or use
  the picture as a webcam in OBS, Discord, Zoom ... (virtual camera).
- **Presets:** save your favourite settings under a name and switch between them.

Three programs, the same engine:

| Program | For |
|---|---|
| `nitid` | The player with light on-screen controls (shown when you move the mouse) |
| `nitid-qt` | The same player with a desktop-style interface (Qt) |
| `nitid-cli` | The command line: export, virtual camera, benchmarks, `info` (what Nitid sees on your PC) |

## What you need

| | |
|---|---|
| **GPU** | An NVIDIA RTX graphics card. Frame generation needs an RTX 40 or 50; DLSS frame generation 6x needs an RTX 50 |
| **Driver** | NVIDIA's proprietary driver (tested: 620.73) |
| **System** | Linux x86_64 with glibc 2.38 or newer: Arch and Arch-based, Ubuntu 24.04+, Debian 13+, Fedora 39+ |
| **Desktop** | Wayland or X11 (tested: KDE Plasma on Wayland) |
| **Optional** | v4l2loopback (virtual camera), Steam with Proton 10+ (DLSS 5) |

## Install

### Arch Linux, CachyOS, EndeavourOS, Manjaro (AUR)

```sh
yay -S nitid-bin               # ready to use: the same files as the GitHub release (recommended)
```

NVIDIA's VFX and DLSS runtimes (`nitid-vfx-runtime`, about 600 MB, and `nitid-dlss-runtime`, about 65 MB, NVIDIA's
licenses) come with Nitid automatically. Nitid then appears in your app menu as **Nitid** and **Nitid Qt**, and in
"Open with" for video files.

| AUR package | What it is |
|---|---|
| [`nitid-bin`](https://aur.archlinux.org/packages/nitid-bin) | Nitid ready to use (all three programs), installed in `/opt/nitid` |
| [`nitid`](https://aur.archlinux.org/pkgbase/nitid) | Nitid built on your PC from source, as four packages: `libnitid` (the engine), `nitid`, `nitid-qt`, `nitid-cli`. Install only the ones you want. Building needs Arch's `cuda` package (5.4 GB) |
| [`nitid-vfx-runtime`](https://aur.archlinux.org/packages/nitid-vfx-runtime) | NVIDIA's VFX runtime (AI upscaling and frame generation), downloaded from NVIDIA during install |
| [`nitid-dlss-runtime`](https://aur.archlinux.org/packages/nitid-dlss-runtime) | NVIDIA's DLSS runtime (DLSS upscaling and frame generation), downloaded from NVIDIA during install |

### Any other distribution (tarball)

1. Download `nitid-X.Y.Z-linux-x86_64.tar.gz` from [Releases](https://github.com/GearHead87/Nitid/releases/latest) and
   extract it anywhere: `tar -xzf nitid-X.Y.Z-linux-x86_64.tar.gz`. Everything Nitid needs is inside.
2. Install NVIDIA's VFX runtime once (about 450 MB download, NVIDIA's license): `bin/nitid-setup-vfx`.
   Optional, for DLSS: `bin/nitid-setup-dlss` (67 MB). Both install into `~/.local/share/nitid` for your user.
3. Optional, an app menu entry: copy `share/applications/*.desktop` into `~/.local/share/applications` and
   `share/icons` into `~/.local/share/icons` (the entries expect `bin/` on your `PATH`).

To check your setup: `nitid-cli info`. It shows your GPU, which AI effects are ready, and where each NVIDIA runtime
was found; if one is missing, it says where it looked and how to install it.

## Use it

| To ... | Do |
|---|---|
| Play a video | Open Nitid from the app menu and pick a file, drop a file on the window, or `nitid video.mp4` (`nitid-qt video.mp4`) |
| Watch a series | Open the first episode: the other videos in its folder follow, in episode order. `F7` / `F8` previous / next file, `F6` (or the List button) shows the playlist. Or `nitid Season1/`, or drop several files |
| Continue where you stopped | Just open the video again (`Home` goes back to the start); `--no-resume` turns it off |
| Another sound track | `A`, or the Audio button (shown when a video has more than one); `nitid movie.mkv --audio-track ja` |
| Chapters | `;` / `'` previous / next chapter; marks on the seek bar; the list in the playlist panel (`F6`) |
| Control it from the desktop | Nitid appears in your desktop's media controls (panel widget, lock screen); headphone and keyboard media buttons work even when another window has the focus. `--no-mpris` turns it off |
| Enhance a game, stream or any window | `W` in the player, or `nitid --capture-screen`: your desktop asks which screen or window, every time |
| Compare with the original | `X`, then drag the line |
| Change the upscaler / frame generation | `V` / `G`, or the Settings panel (`P`) |
| Subtitles | `T` (or the Subtitles button) opens their panel; `J` changes the track; drop a subtitle file on the window, or `nitid video.mkv --sub video.srt` |
| Change the speed | `8` slower, `9` faster, `Backspace` normal, or the speed button next to the time |
| Record what you watch | `F9`: saved to `~/Videos/Nitid` with the file's sound |
| Export a file | `nitid-cli export video.mp4 -o out.mkv --upscale ultra --size 3840x2160` |
| Use it as a webcam | `F10`, or `nitid --camera`. Needs v4l2loopback; if its driver isn't loaded, your desktop asks for your password to load it |
| Save your settings | The Settings panel, or `nitid-cli presets save NAME`; `K` switches presets; `nitid --preset NAME` |
| DLSS 5 | `nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll` once (a copy you supply; Nitid doesn't download it), then `E` |

`nitid --help` and `nitid-cli --help` list every option. **What each setting does and which to choose:** the
[user guide](docs/user-guide.md).

## Keys

| Key | Action | Key | Action |
|---|---|---|---|
| `Space` | Pause / play | `V` | Upscaler: VSR / DLSS / FSR 1 / NIS / off |
| `Left` / `Right` | Seek 5 s | `B` | VSR quality |
| `PageDown` / `PageUp` | Seek 60 s | `G` | Frame generation on / off |
| `Home` | Back to the start | `A` | Next sound track |
| `F7` / `F8` | Previous / next file | `;` / `'` | Previous / next chapter |
| `F6` | Playlist and chapters | | |
| `Up` / `Down`, `M` | Volume, mute | `D` | Frame generation: VFX / DLSS |
| `F11` or `F` | Fullscreen | `2` `3` `4` `6`, `0` | Frame generation 2x ... 6x, or one per refresh |
| `X` | Compare | `E` | DLSS 5 on / off |
| `T`, `J`, `Y` | Subtitles: panel, track, show / hide | `-` / `=` | Subtitles 100 ms earlier / later |
| `8` / `9`, `Backspace` | Slower / faster, normal speed | `,` / `.` | Sound 10 ms earlier / later |
| `F9` | Record | `F10` | Virtual camera |
| `O` | Open a file | `W` | Capture a screen or window |
| `P` | Settings | `I` | Stats |
| `K` | Next preset | `Tab` | Hide / show the controls |
| `F1` | All keys | `Esc` or `Q` | Quit |

Change any key in `~/.config/nitid/keys.conf`; `nitid --keys` prints the full list with your changes.

## Your files

| Where | What |
|---|---|
| `~/.config/nitid/keys.conf` | Your keys |
| `~/.config/nitid/subtitles.conf` | Your subtitle style |
| `~/.config/nitid/presets/` | Your presets |
| `~/Videos/Nitid` | Recordings (`F9`) |
| `~/.local/state/nitid/resume` | Where each video was left (delete it to forget them all) |
| `~/.local/share/nitid` | NVIDIA's runtimes installed by the setup scripts (the AUR packages use `/usr/lib/nitid`) |

To remove the per-user runtimes: `nitid-setup-vfx --uninstall`, `nitid-setup-dlss --uninstall`,
`nitid-setup-dlss5 --uninstall`. AUR: `yay -R nitid-bin nitid-vfx-runtime nitid-dlss-runtime`.

## Documents

- [docs/user-guide.md](docs/user-guide.md): what each setting does, good settings for common videos, fixing problems
- [CHANGELOG.md](CHANGELOG.md): what each version changed
- [docs/building.md](docs/building.md): building from source, running
- [docs/releasing.md](docs/releasing.md): how releases and the AUR packages are built and published
- [docs/architecture.md](docs/architecture.md): how the engine works
- [docs/development.md](docs/development.md): how we work: building a feature or fix, testing it locally, releasing
- [PLAN.md](PLAN.md): the plan and findings; tests in [tests/](tests/) and [tools/spikes/](tools/spikes/)

## License

Nitid is under the [MIT license](LICENSE). The release tarball also contains other projects' libraries under their
own licenses ([THIRD-PARTY-NOTICES.md](packaging/linux/THIRD-PARTY-NOTICES.md)). NVIDIA's VFX and DLSS runtimes
are NVIDIA software under NVIDIA's licenses: Nitid doesn't include them; the setup scripts and the AUR packages
download them from NVIDIA. DLSS 5 is never included or downloaded. Nitid is not sponsored or endorsed by NVIDIA.
