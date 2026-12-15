# Changelog

All notable changes to Nitid. The format follows [Keep a Changelog](https://keepachangelog.com/en/1.1.0/) and
versions follow [Semantic Versioning](https://semver.org/) (0.x: minor versions may change behaviour).

How releases use this file: `scripts/bump-version.sh X.Y.Z` turns "Unreleased" into a version section, and the
release workflow puts that section at the top of the GitHub release, followed by the list of commits.

## [Unreleased]

## [0.14.1] - 2026-12-15

### Fixed

- **When a player can't start, it now says why.** Started from the app menu or a file manager, a player that couldn't
  start (no NVIDIA driver, the driver updated without a restart, Vulkan or CUDA not working) closed without a word:
  the reason was only printed for a terminal nobody saw. Now a message box says what went wrong and what to do (for
  example "If you just updated the driver, restart the PC"). The same happens if the GPU fails while playing. From a
  terminal nothing changes: the text is printed there, with no message box.
- **nitid-qt quit without a message when the GPU failed while playing**; it now shows why, like nitid.
- **Opening a file that doesn't exist** ("Open with" on a moved file, an old path) opens the player, which says it
  can't open the file, instead of closing at once.

## [0.14.0] - 2026-12-12

Desktop media controls and a user guide.

### Added

- **Desktop media controls (MPRIS)**, in both players.
  - Nitid shows up in the desktop's media controls: KDE Plasma's media widget and lock screen, GNOME's notification
    area. They show the title, the length and the position, and can play, pause, stop, seek and go to the
    previous / next file; the volume and the speed can be changed from there too.
  - Headphone buttons and the keyboard's media keys go through them, so they work while another window has the
    focus.
  - The desktop gets its answer at once, even while Nitid's window is minimized.
  - `--no-mpris` turns it off.
- **User guide** ([docs/user-guide.md](docs/user-guide.md), also in the tarball's `share/doc/nitid`): what each
  setting does, good settings for common kinds of video, how to see whether the GPU keeps up, and fixes for common
  problems.

### Fixed

- **nitid-qt stopped while its window was minimized** (or on another virtual desktop, or the screen locked): the
  picture stopped while the sound went on, and once the window came back the sound fell silent. It now plays on, in
  sync, like nitid.

## [0.13.0] - 2026-12-11

Everyday player features, in both players (`nitid` and `nitid-qt`).

### Added

- **Playlist / next file.**
  - Open one video and the other videos in its folder follow it, in episode order ("Episode 2" before "Episode 10").
    Give several files or a folder on the command line, or drop several files on the window, and those become the
    playlist.
  - At the end of a file the next one plays.
  - **F7 / F8** (and the keyboard's previous / next media keys) go to the previous / next file. The control bar has
    `|<` `>|` buttons, and a **Playlist panel** (F6, or the "List" button) shows every file: click one to play it.
  - `--no-folder` plays only the files given. `--no-next` stops at the end of each file.
- **Resume where you left off.**
  - Reopening a video continues where you stopped, with a notice ("resuming at 12:34"). **Home** goes back to the
    start.
  - A video watched to the end (the last 15 s or 5 %), or left in its first 10 s, starts from the beginning next time.
  - The positions are kept in `~/.local/state/nitid/resume`. `--no-resume` turns it off; `--start` wins over it.
- **Choosing the sound track** (languages, commentary, stereo / surround versions).
  - **A** switches to the next track, and the **Audio** button lists them (shown when a file has more than one).
    The sound changes at once, in sync with the picture.
  - The language chosen is kept for the next files in the playlist.
  - `--audio-track 2` or `--audio-track ja` picks one from the start. `nitid-cli export --audio-track` copies the
    chosen track, and recordings (F9) copy the track playing.
- **Chapters.**
  - Marks on the seek bar, and the chapter's name in the seek bar's tooltip.
  - **;** goes back to the start of the chapter (or to the one before, near its start), **'** to the next one.
  - The Playlist panel lists the chapters: click one to go there.
- The media keys' play / pause key pauses and plays.

### Changed

- `nitid` and `nitid-qt` take several files or folders on the command line (before: one file).
- `nitid-qt`'s control bar buttons are as wide as their text, so the seek bar keeps its room.

## [0.12.2] - 2026-12-02

### Changed

- **Arch Linux (AUR): DLSS comes with Nitid.** `nitid-bin` and `nitid` now depend on `nitid-dlss-runtime`, like
  `nitid-vfx-runtime`, so `yay -S nitid-bin` gives you DLSS upscaling and DLSS frame generation too. Before, it was
  an optional extra that was easy to miss.
- **`nitid-cli info` shows where each NVIDIA runtime came from, and why:** for example
  `from /usr/lib/nitid/dlss (installed for all users)`, `from ~/.local/share/nitid/vfx/... (your user's copy, from
  nitid-setup-vfx)` or `(set by NITID_DLSS_DIR)`. For DLSS 5 it shows the DLL and the helper it uses.
- **Clearer messages when a runtime is missing:** they name the AUR package as well as the setup script, and list
  the folders Nitid searched. The players show them, wrapped, when you point at a choice that isn't available.
- **`NITID_VFX_DIR` now means "only this folder"**, like `NITID_DLSS_DIR`. Before, Nitid quietly looked elsewhere
  when the folder had no runtime. Remember that variables set in `~/.bashrc` only reach programs started from a
  terminal, not from the app menu.

## [0.12.1] - 2026-12-01

### Added
- **Arch Linux (AUR):** `yay -S nitid-bin` (the release, prebuilt) or `yay -S nitid` (built from source; four
  packages: `libnitid`, `nitid`, `nitid-qt`, `nitid-cli`). NVIDIA's runtimes come as `nitid-vfx-runtime` (installed
  with Nitid) and `nitid-dlss-runtime` (optional), downloaded from NVIDIA during install into `/usr/lib/nitid`. Every
  release now publishes them automatically after the GitHub release, once they pass a build and a clean-install test.
- **App icon:** a low-resolution corner grown into a sharp frame, in the app menu and the task bar (both players).
- **License:** Nitid is under the MIT license (`LICENSE`, also in `share/doc/nitid`).
- **App menu entries:** `nitid.desktop` and `nitid-qt.desktop` (Video Player, "Open with" for video files), installed
  into `share/applications`. The windows' Wayland app id / X11 class now match them (`nitid`, `nitid-qt`).
- **NVIDIA runtimes for all users:** Nitid also finds the VFX and DLSS runtimes in `/usr/lib/nitid/vfx` and
  `/usr/lib/nitid/dlss` (where distro packages install them), wherever Nitid itself is installed.

### Changed
- `cmake --install` installs `nitid-setup-vfx`, `nitid-setup-dlss` and `nitid-setup-dlss5` (before, only the tarball
  script copied them).

## [0.12.0] - 2026-11-30

### Added

- **Playback speed** for video files in `nitid` and `nitid-qt`: 0.25×, 0.5×, 0.75×, 1×, 1.25×, 1.5×, 1.75×, 2×,
  3× or 4×.
  - **Choosing it:** a speed button in the control bar (its menu lists the steps), the keys `8` slower, `9` faster
    and `Backspace` normal (in keys.conf), or `--speed`. The window title shows it when it isn't 1×.
  - **The sound keeps its pitch** (SoundTouch) and stays in sync with the picture; at 1× the sound is unchanged.
  - **Slow motion is smooth:** frame generation fills it to the display's refresh rate.
  - **When faster than the display,** only the frames it will show are prepared.
  - **The rest follows:** subtitles and seeking work at any speed, and the speed is kept for the next file.
    Recordings stay in the video's own time (they play back at normal speed, with the file's sound).
  - **Live input** (screen capture) always runs at 1×.
  - **Bundled:** SoundTouch 2.4.1 is in the tarball.
  - Test: [tests/v0.12/01-speed](tests/v0.12/01-speed/NOTES.md).

### Fixed

- **Test media:** the 0.11 subtitle test files were in a folder named `subs`, which Nitid auto-loads beside every
  video. It is now `results/media/subtitle-tests` (tests only; the apps didn't change).

## [0.11.0] - 2026-11-30

### Added

- **Subtitles** in `nitid` and `nitid-qt`.
  - **The video's own tracks:** SRT, ASS / SSA (with their styles, effects and the fonts the file carries), WebVTT,
    MP4 text, and picture subtitles (Blu-ray PGS, DVD VobSub, DVB).
  - **External files:** `.srt .ass .ssa .vtt .sub .sup .idx`, from "Load file…", by dropping one on the window, or
    with `--sub FILE`.
    - **Found by themselves** when their name starts like the video's (`Movie.srt`, `Movie.en.srt`), or when they
      are in a `Subs` / `Subtitles` folder beside it.
    - **Text encoding:** UTF-8 and UTF-16 are recognised; older files can be read in a chosen encoding (Windows-1252,
      -1256, ISO-8859-x, Shift-JIS, GB18030 …). Changing it reads the file shown again.
  - **Drawn sharp and steady:** at the window's own resolution after upscaling and frame generation, so the text is
    never scaled or warped and every generated frame shows it.
  - **Subtitles button and panel** beside Settings (`T`):
    - track (Off, the video's tracks, loaded files) and show / hide;
    - delay, with −100 / +100 ms buttons;
    - font (your installed fonts), size, bold, colour;
    - outline, shadow, or a background box, each with its colour;
    - height from the bottom, optionally in the black bars;
    - for ASS / SSA: the file's own look, or yours;
    - encoding, and preferred languages.
  - **Which track opens:** your preferred languages first (the file's default track among them first), else
    forced subtitles, else the file's default track, else a subtitle file found beside the video.
    `--sub-track off | N | LANG` and `--sub-lang en,bn` choose on the command line.
  - **Keys:** `J` next track (and off), `Y` show / hide, `-` / `=` 100 ms earlier / later, `T` the panel (all in
    keys.conf).
  - **Saved:** the look, delay and languages are kept in `~/.config/nitid/subtitles.conf`. `--sub-style KEY=VALUE`
    and `--sub-delay MS` change them for one run.
  - **Burnt in (optional):** "In recordings and the camera" draws them into recordings (F9) and the virtual camera
    (F10).
  - **Export:** `nitid-cli export --sub FILE` or `--sub-track N|LANG` burns them into the video.
  - **Bundled:** libass 0.17.4 with FriBidi and HarfBuzz, in the tarball (fonts come from the system's fontconfig).
  - Test: [tests/v0.11/01-subtitles](tests/v0.11/01-subtitles/NOTES.md).

### Changed

- **CI:** the dependency cache now starts from the last one when the build script changes, so Qt (about 40
  minutes) is rebuilt only when Qt itself changes.

## [0.10.2] - 2026-11-30

### Added

- **The virtual camera sets itself up** (nitid and nitid-qt, F10 / "Virtual camera" / `--camera`).
  - **If v4l2loopback isn't loaded,** your desktop asks for your password, then Nitid loads the driver and starts
    the camera. It's the same polkit prompt OBS uses: the desktop checks the password and runs only that one command
    (`modprobe v4l2loopback ... card_label="Nitid Camera"`) as root. Nitid never sees the password.
  - **If another program loaded the driver** (OBS, with its own "OBS Virtual Camera"), Nitid adds a "Nitid Camera"
    device beside it (`v4l2loopback-ctl add`, the same prompt) rather than sharing OBS's.
  - **While the prompt is open,** the player keeps playing and the button waits.
  - **Cancel** leaves a clear message, and quitting closes the prompt.
  - **No prompt when it can't help:** the driver isn't installed (it says to install v4l2loopback-dkms), or
    `--camera DEVICE` was given.
  - `nitid-cli camera` still only prints the `modprobe` line, so scripts never wait on a prompt.
  - Test: [tests/v0.10/03-camera-setup](tests/v0.10/03-camera-setup/NOTES.md).

### Changed

- The camera prefers the v4l2loopback device labelled "Nitid Camera" (all three apps), then the first one.

## [0.10.1] - 2026-11-30

Fixes for `nitid-qt`. Test results: [tests/v0.10/02](https://github.com/GearHead87/Nitid/blob/main/tests/v0.10/02-nitid-qt-fullscreen/NOTES.md).

### Fixed
- **`nitid-qt` froze after switching to fullscreen or back** (a GPU fault: after a resize Qt kept sampling the
  destroyed video image when the driver gave the new one the same handle; the device was lost and the picture
  stopped). Happened in most runs with the release tarball. Builds against Qt 6.12.0 can still stop in fullscreen
  when the window loses focus (Qt 6.12.0's own bug, fixed in 6.12.1, which the tarball bundles).
- **`nitid-qt`'s controls lagged behind the mouse:** sliders jumped back while dragged and the compare line trailed
  the picture's split. Edits now show at once, and late engine reports no longer overwrite them.

## [0.10.0] - 2026-11-29

Phase 7, part 2: **`nitid-qt`**, the player with a Qt Quick interface, next to `nitid` (which keeps its Dear ImGui
overlay). Same engine, same player logic, same options, keys, presets and picture. Test results:
[tests/v0.10](https://github.com/GearHead87/Nitid/blob/main/tests/v0.10/README.md).

### Added
- **`nitid-qt`** (`bin/nitid-qt`): a desktop-style interface in Qt Quick (QML).
  - **Controls:** a control bar (play / pause, seek bar, volume, record, panels, fullscreen; screen capture: what
    is captured and "Change..."), a settings panel with every section of `nitid`'s (presets, upscaling, clean-up,
    DLSS 5 with layer tabs, picture, output, frame generation, view, screen capture, sound), the stats and keys
    panels, on-screen notices, the compare line, file dialogs (the desktop's own), drag and drop.
  - **The same as `nitid`:** command-line options, keys.conf, presets and all test hooks (shared player logic,
    `apps/core`). Without controls its picture is bit for bit `nitid`'s.
  - **How it draws:** Qt Quick runs on Nitid's own Vulkan device; the engine draws each frame into an image (texture
    output, 0.9) that Qt shows under the controls. The engine is used only on Qt's render thread.
- **Arch Linux build** (`packaging/arch`, also in CI and required for releases): Nitid compiled from source against
  Arch's own packages (newest GCC, CUDA, FFmpeg, SDL3, Qt), so newer tools can't break the build unnoticed.

### Changed
- **Release tarball:** includes Qt 6.12.1 for `nitid-qt` (built from Qt's sources, LGPL-3.0, Vulkan only: no OpenGL,
  widgets, ICU or OpenSSL; libraries in `lib/`, plugins and QML modules in `lib/qt6/`). The tarball is 38 MB (was
  13 MB). From the system `nitid-qt` needs fontconfig, freetype, xkbcommon and the Wayland client libraries (X11
  sessions: the xcb libraries), standard on desktops.
- **Building:** `NITID_BUILD_QT` (on; skipped with a warning when Qt 6.7+ is missing), `NITID_DEPLOY_QT` (copies Qt
  into the install prefix, for the tarball).

### Known limits
- **`nitid-qt` timing:** Qt owns the swapchain, so the engine can't see when frames reach the screen: missed
  refreshes are counted from the gaps between frames, and the A/V-sync and capture-to-screen delays use an estimate
  (3 refreshes).
- **Qt 6.12.0 (some distros) prints its own Vulkan validation messages** with `--validation`
  (`VUID-VkImageCreateInfo-initialLayout-12478`); fixed in Qt; harmless. The bundled Qt is 6.12.1.
- **CI:** a change to the bundled-library build rebuilds Qt there once (about 40 minutes).

## [0.9.0] - 2026-11-29

Phase 7, part 1: the groundwork for `nitid-qt`, a second desktop app with a Qt Quick interface next to `nitid`.
Nothing changes for users: `nitid` behaves, looks and prints exactly as in 0.8.0 (tested bit for bit). Test
results: [tests/v0.9](https://github.com/GearHead87/Nitid/blob/main/tests/v0.9/README.md).

### Added
- **Texture output in the engine** (`Engine::attach_texture_output`, `texture_image`, `render_texture_frame`):
  for an app whose UI toolkit owns the window's swapchain. The engine draws the window picture (letterboxed
  video, compare view) into an image the app samples, recording its commands into the app's command buffer.
  - Spike Q1 shows it with Qt Quick on Nitid's own Vulkan device: the same picture as `nitid`, bit for bit, and
    the same pacing (165 fps at 165 Hz, with and without frame generation). [tools/spikes/q1-qt-quick](https://github.com/GearHead87/Nitid/blob/main/tools/spikes/q1-qt-quick/NOTES.md).
  - `VulkanDevice` gained `queue_index`; `TextureTarget`, `TextureImage` are new in `window.hpp`.

### Changed
- **Shared app core** (`apps/core`): the player logic that is not drawing (opening files and live input, the
  actions behind the keys, presets, recording and camera toggles, notices, the window title, terminal output,
  test hooks) and the GUI apps' command line moved out of `apps/nitid` into a library both GUI apps use.
  `apps/nitid` is now only the SDL window and the Dear ImGui interface.
- **Engine:** window output goes through an `output::Presenter` interface (the swapchain presenter and the new
  texture presenter share the code that draws the picture).

### Known limits
- **`nitid-qt` itself comes in 0.10.** The spike is a test program, not shipped.
- **Texture output timing:** the engine can't see when frames reach the screen; it counts gaps between frames, and
  the A/V-sync delay is an estimate (3 refreshes) unless the app passes one.

## [0.8.0] - 2026-11-29

Phase 5, output and polish: export and recording with NVENC, a virtual camera, picture adjustments (sharpening,
anti-aliasing, colour, 3D LUTs), presets and configurable keys. (Gamepad control and an Arch package come later.)
Test results: [tests/v0.8](https://github.com/GearHead87/Nitid/blob/main/tests/v0.8/README.md).

### Added
- **Export** (`nitid-cli export in.mp4 -o out.mkv [settings] [--size 3840x2160] [--start --duration] [--codec hevc|h264|av1]
  [--quality 23 | --bitrate KBPS]`): renders a video through everything Nitid does and encodes it with NVENC.
  - **Sound:** copied from the source, sample-exact.
  - **Containers:** MKV, MP4, MOV.
  - **No CPU copies:** frames go RGBA → NV12 on the GPU straight into the encoder.
  - **Speed:** about 20x real time at 1080p and 5x when upscaling to 4K on an RTX 5080.
- **Recording in the player** (F9, the Rec button, "Output" in the settings panel, `--record FILE`, `--record-dir`,
  `--record-codec`, `--record-quality`): records the enhanced picture (not the controls), with generated frames, to
  `~/Videos/Nitid`.
  - **Files:** the file's sound is copied in sync, and pausing pauses the recording. A seek saves and ends it.
  - **Screen capture:** records video only.
- **Virtual camera** (F10, "Output" in the settings panel, `nitid --camera [DEVICE]`, `nitid-cli camera in.mp4`): Nitid's picture as a webcam through
  v4l2loopback, for browsers, OBS, Discord or Zoom.
  - **Format:** YUYV at a fixed size (default 1920x1080, scaled to fit), up to 60 fps.
  - **Sources:** works with screen capture too, and keeps sending while paused.
  - **Setup:** needs `sudo modprobe v4l2loopback exclusive_caps=1 card_label="Nitid Camera"`.
- **Picture adjustments** ("Picture" in the settings panel, `--adjust aa=fxaa,sharpen=0.3,contrast=1.1`, `--lut file.cube`):
  - FXAA anti-aliasing and sharpening (FSR 1's RCAS).
  - Brightness, contrast (an S-curve that never clips), saturation, gamma, temperature.
  - A `.cube` 3D LUT with a strength setting.
  - **Where:** after upscaling and DLSS 5, before frame generation.
  - **Cost:** 0.14 ms per 1080p frame with everything on. The sliders apply while dragging without restarting anything.
- **Presets**: named settings in `~/.config/nitid/presets` (readable `key = value` files).
  - **Player:** "Presets" in the settings panel (Load, Save, Delete, Defaults), and K for the next preset.
  - **Command line:** `--preset NAME` in `nitid`, `bench`, `export` and `camera` (options given with it change only what they name), and
    `nitid-cli presets list|show|save|delete`.
- **Configurable keys**: `~/.config/nitid/keys.conf` (`action = key`, `action = none`). `nitid --keys` prints the
  current keys; the help (F1) shows the keys in use.

### Changed
- **Bundled FFmpeg:** now has NVENC (H.264, HEVC, AV1) and the MKV / MP4 / MOV muxers (still LGPL; NVENC is opened from
  the driver at run time).
- **Shared options:** the settings options are shared by `nitid` and every `nitid-cli` command.
- Engine API:
  - **Recording and camera:** `start_recording` / `stop_recording` / `recording` / `last_recording` (`RecordOptions`, `RecordResult`,
    `VideoCodec`), and `start_camera` / `stop_camera` / `camera_active` (`CameraOptions`).
  - **Settings:** `Settings::adjust` (`Adjust`, `AntiAlias`); `settings_to_text`, `settings_from_text` and the preset functions.
  - **Stats:** `Stats` gained the recording, camera and picture fields.

### Known limits
- **Keys:** no modifiers (Ctrl / Alt), and no gamepad yet.
- **Anti-aliasing:** FXAA only (no SMAA).
- **Recording a file:** a seek ends it, because the copied sound must stay continuous.
- **Virtual camera:** v4l2loopback must be loaded as root once per boot.

## [0.7.0] - 2026-11-29

DLSS 5 with several layers, each with its own controls (Veyra-style stacking), and screen capture that asks which
screen or window every time.
Test results: [tests/v0.7](https://github.com/GearHead87/Nitid/blob/main/tests/v0.7/README.md).

### Added
- **DLSS 5 layers**: up to 4 DLSS 5 passes, each running on the previous one's result, each with its own controls.
  In the settings panel: layer tabs with "+", On / Copy / Reset / Remove. On the command line:
  `--enhance-layer SPEC`, repeated (`nitid` and `nitid-cli bench`). For example,
  `--enhance-layer style=natural,intensity=0.8 --enhance-layer style=cinematic,strength=0.5`.
  - **One trip per frame**: all layers run on the GPU inside the helper, one after another. Each extra layer adds
    its own GPU time (about 4.3 ms at 1080p on an RTX 5080) and about 400 MB of GPU memory. Four layers at 1080p
    manage 53 real frames per second.
  - **No change for one layer**: one default layer gives exactly the 0.6.0 picture.
- **Model controls per layer**, besides style and intensity:
  - local tone (0–100%): how much the model changes light and shade. At 0 the original lighting stays and detail is still re-rendered.
  - local structure (0–100%): how much detail and texture it adds.
  - skin (0–200%): skin detail. By default skin follows local structure.
- **Mix controls per layer**, applied after the model, every frame:
  - strength (0–200%): how much of the layer's change is kept.
  - brightness change (0–200%) and colour change (0–200%): the light / shade part and the colour part of the change.
    For example, colour change 0 gives DLSS 5's shading and detail with the video's own colours.
- **Bench**: the GPU time of each layer.
- **Screen capture: change what is captured**: **W** or the new **Change...** button in the live control bar opens the desktop's dialog again.

### Changed
- **Screen capture asks which screen or window every time.** Before, the desktop remembered the first choice, and
  there was no way to pick another one. The old saved choice is deleted. `--remember-capture` brings back the
  old behaviour (no dialog after the first time).
- Engine API:
  - **Settings:** `Settings::dlss5_layers` (`std::array<Dlss5Layer, kMaxDlss5Layers>`) and `dlss5_layer_count` replace
    `dlss5_style` and `dlss5_intensity`.
  - **New functions:** `dlss5_layer_spec()`, `parse_dlss5_layer()`, `set_dlss5_layers()`, `dlss5_layer_name()`, `dlss5_active_layers()`.
  - **Stats:** `Stats` gained `enhance_layers` and `avg.enhance_layer_gpu_ms`.
  - **Screen capture:** `ScreenCaptureOptions::remember` is now off by default.
- **Keys:** N and [ / ] change the first DLSS 5 layer.
- **Helper protocol:** version 2. The helper and libnitid always ship together.

### Fixed
- **Screen capture dialog:** when Nitid stops waiting (quit, or opening something else), it is now withdrawn
  instead of staying on the desktop.

### Known limits
- **Cost:** each layer costs about as much as the first one. Two layers after upscaling to 4K manage only about 29 real
  frames per second. Auto placement runs DLSS 5 before upscaling at 4K (two layers: 79 fps).
- **Changing a layer's model setting** re-creates that layer's effect (about 0.1 s). Its history starts over.
- **Taste:** what the layers and controls do to the look is a matter of taste. The tests show how much each one changes.

## [0.6.0] - 2026-11-29

DLSS 5 (NVIDIA DLSS Neural Rendering) on Linux: a new "Enhance" stage that re-renders lighting, skin and materials,
running NVIDIA's Windows DLL in a small helper under Proton from your Steam installation.
Test results: [tests/v0.6](https://github.com/GearHead87/Nitid/blob/main/tests/v0.6/README.md).

### Added
- **DLSS 5** (`--enhance dlss5`, `dlss5-natural`, `dlss5-cinematic`; `E` on / off, `N` style, `[` / `]` intensity;
  "Enhance" in the settings panel). It runs on every real frame after upscaling and before frame generation, so it
  works with every upscaler and both frame generators. Styles: default, natural, cinematic; intensity 0–100%.
  About 4.8 ms per 1080p frame and 15 ms per 4K frame on an RTX 5080; no added flicker or ghosting in the tests.
- **Where DLSS 5 runs** (`--enhance-at auto|before|after`): after upscaling adds the most detail; before upscaling
  is much cheaper at large sizes (1080p video to 4K: 4.8 instead of 15 ms per frame) and looks close. Auto: after
  up to 2560x1440, before above that and for screen capture (where processing time is latency).
- **The DLSS 5 helper** (`lib/nitid/dlss5/nitid-dlss5-helper.exe`, built with MinGW): starts in the background in
  about 0.7 s (frames show unprocessed meanwhile), shares frames with Nitid through a `/dev/shm` file with no CPU
  copies (0.8 ms per 1080p frame), and stops when DLSS 5 is turned off or Nitid exits. Its own Proton prefix lives
  in `~/.cache/nitid/dlss5`.
- **Proton discovery**: every Proton in Steam (all library folders and `compatibilitytools.d`), the newest GE-Proton
  first, then the newest Proton. `--proton NAME` (or `$NITID_PROTON`) picks one. `nitid-cli info` lists them.
- `nitid-setup-dlss5 <file>`: checks and installs `nvngx_dlssnr.dll`, which you supply (see Known limits).
- `nitid-cli bench --enhance ...`; `Engine::wait_for_effects()` waits for the helper before headless rendering.

### Changed
- Engine API: `Settings::enhance` (`Enhance`), `dlss5_style` (`Dlss5Style`), `dlss5_intensity`, `dlss5_placement`
  (`Dlss5Placement`), `parse_enhance()`, `enhance_name()`; `EngineOptions::proton`; `Capabilities` gained `dlss5`,
  `dlss5_error`, `dlss5_proton`, `protons`; `Stats` gained `enhance_active`, `enhance_note`,
  `enhance_before_upscale`, `avg.enhance_ms` and `avg.enhance_gpu_ms`.
- The release build needs MinGW (g++-mingw-w64) for the helper; other builds skip it when MinGW is missing.

### Known limits
- **Nitid does not include or download DLSS 5.** NVIDIA has not released DLSS Neural Rendering publicly or for
  Linux; the tested `nvngx_dlssnr.dll` (310.8.0) comes from outside NVIDIA's SDKs. You supply a copy you have the
  right to use, and `nitid-setup-dlss5` installs it.
- Needs Proton from Steam (tested: Proton 10.0, 11.0, Experimental, GE-Proton10-34, GE-Proton11-12,
  Proton-CachyOS 11.0), and an RTX GPU that can run the DLL (tested on RTX 50).
- DLSS 5 changes the look of the video (lighting, colour grade, skin); whether that is better is a matter of taste.
- At 4K after upscaling it manages about 55 real frames per second; Auto placement avoids that by running it before
  upscaling.

## [0.5.0] - 2026-11-28

NVIDIA DLSS on video, natively on Linux: DLSS upscaling and DLSS frame generation (up to 6x) next to the VFX ones.
Test results: [tests/v0.5](https://github.com/GearHead87/Nitid/blob/main/tests/v0.5/README.md).

### Added
- **DLSS Super Resolution** as a fourth upscaler (`--upscale dlss`, or `dlss-j/k/l/m` for a preset; `V` cycles
  VSR → DLSS → FSR 1 → NIS → off). Up to 3x; at the video's own size it runs as DLAA. Motion vectors come from the
  GPU's optical flow engine; the history is reset at scene cuts and seeks. Auto preset: M when upscaling, K for
  DLAA (the best on video in the tests). 0.7–0.9 ms per frame to 1080p plus ~0.5 ms optical flow.
- **DLSS Frame Generation** (`--frame-gen dlss` or `dlss-lite`; `D` switches VFX ↔ DLSS, `H` full ↔ lite, `6` for
  6x): 2x–6x on RTX 50 (2x on RTX 40), in files, windows and live smooth mode. "Per refresh" picks the whole step
  closest to the display (24 fps at 165 Hz: 6x). Lite mode uses optical flow and costs 0.3 ms per generated
  1080p frame at 6x.
- **Hardware optical flow** (`VK_NV_optical_flow`) for DLSS's motion vectors.
- `nitid-setup-dlss`: downloads NVIDIA's DLSS runtime (67 MB, from NVIDIA's DLSS SDK on GitHub, SHA-256 checked)
  into `~/.local/share/nitid/dlss`. `nitid-cli info` shows DLSS and optical flow availability.

### Changed
- The DLSS code lives in its own module, `lib/libnitid-dlss.so`, which libnitid loads at run time (NVIDIA's SDK
  license must not mix with an open-source license). Without it, or without the runtime, DLSS is simply unavailable.
- Engine API: `Upscaler::Dlss`, `DlssPreset`, `FrameGen::DlssFrameGen`, `DlssFrameGenMode`, `frame_gen_name()`;
  `Capabilities` gained `dlss_*` and `optical_flow`; `Stats` gained `upscaler_mode`, `frame_gen_multiplier`,
  `frame_gen_max_multiplier` and `avg.motion_ms`.
- The Vulkan device enables NGX's extensions, buffer device address, optical flow and a third queue (pipeline
  thread). Headless engines create the device in `Engine::create()`.

### Known limits
- **On compressed video DLSS is not better than VSR / VFX.** DLSS upscaling (best: preset M with motion vectors)
  scores about bicubic, 1.5–2.7 dB below VSR HIGH; DLAA softens rather than cleans up. DLSS frame generation is
  0.2–1.4 dB (full) / 0.6–2.8 dB (lite) below VFX MEDIUM. VSR and VFX frame generation stay the defaults; DLSS is
  for speed (high multipliers, 4K) and up to 3x upscaling.
- DLSS 5 (neural rendering) is not available on Linux: NVIDIA ships no Linux library for it (tools/spikes/S10).

## [0.4.0] - 2026-11-26

### Added
- **Live input from PipeWire** (`nitid --pipewire <node>`): any PipeWire video node (the path screen capture uses),
  upscaled and shown at the display rate. `--live-mode low-latency` (default: the newest frame, ~28 ms from
  arrival to screen with a 60 fps source) or `smooth` (frame generation between captured frames, one frame later).
  DMA-BUF frames are imported through Vulkan; shared memory works too.
- **Screen capture** (`nitid --capture-screen`, or "Capture the screen..." in the window): the desktop's portal asks
  which screen or window to share and remembers the choice. Zero-copy DMA-BUF from the compositor (0.33 ms per
  1440p frame), 165 fps, ~22 ms from capture to screen in low-latency mode. `L` switches low latency / smooth.

### Changed
- Engine API: `open_pipewire`, `open_screen_capture` (`ScreenCaptureOptions`), `Settings::live_mode`,
  `SourceInfo::live`; `Stats` gained capture status, arrival rate, capture → screen latency, dropped frames.
- The Vulkan device uses a second queue (capture) and enables DMA-BUF import when available.

### Known limits
- No capture-card input and no sound capture. Screen capture needs a Wayland desktop with xdg-desktop-portal
  (tested: KDE Plasma 6); put Nitid on another screen than the one it captures.
- Frame generation HIGH still misses some refreshes now and then (see 0.3.0).

## [0.3.0] - 2026-11-26

Smooth frame generation at every quality, a side-by-side compare view, and optional clean-up. Test results:
[tests/v0.3](https://github.com/GearHead87/Nitid/blob/main/tests/v0.3/README.md).

### Added
- **Render-ahead:** upscaling and frame generation run on their own thread, preparing frames for the coming
  refreshes. Frame generation HIGH is now smooth at 165 Hz: when a frame takes longer than a refresh, Nitid makes
  one every 2nd (3rd, 4th) refresh, evenly paced (0.2.0: ~100 fps with 1000+ missed refreshes in 12 s). Changing
  settings while playing no longer freezes the window while AI models load.
- Stats: late frames, frame-gen stride.
- **Clean-up** (`--cleanup denoise|deblur[-strength]`, Settings → Clean-up): VFX VSR's same-size denoise / deblur
  models when the video is not upscaled. Off by default: denoise changes little, deblur makes the picture crisper
  (higher VMAF, lower PSNR).
- **Compare view** (`X`, Settings → View, `--compare`): the original on the left, Nitid on the right; drag on the
  picture to move the line.

### Changed
- Engine API: `Settings::compare`, `Settings::cleanup` / `cleanup_strength`, `Engine::set_compare_split`,
  `parse_cleanup`; `Stats` gained `late_frames`, `frame_gen_stride`, `cleanup_active`, the picture rectangle.
- The window's CUDA copies run on their own high-priority stream; the AI pipeline's stream is low priority.

### Known limits
- Frame generation HIGH still misses some refreshes now and then (0–50 in 12 s at 165 Hz) when a ~10 ms
  generation burst holds the GPU at the wrong moment; MEDIUM is clean.
- No HDR output and no screen capture yet.

## [0.2.0] - 2026-11-26

Nitid becomes a complete video player: sound in sync, seeking, on-screen controls, and non-AI upscalers for any
NVIDIA GPU. Test results: [tests/v0.2](https://github.com/GearHead87/Nitid/blob/main/tests/v0.2/README.md).

### Added
- **FSR 1 and NIS upscaling** (`--upscale fsr|nis`, `--sharpness 0..1`; `V` cycles VSR / FSR 1 / NIS / off):
  AMD FidelityFX FSR 1 (EASU + RCAS) and NVIDIA Image Scaling, ported to CUDA. Work on any NVIDIA GPU without
  the VFX runtime; 0.06–0.08 ms per 1080p frame. NIS scales up to 2x.
- **Seeking**: Left / Right ±5 s, PgDn / PgUp ±60 s, Home; `--start` in both apps. Frame-exact; the first frame
  after a seek takes 11–38 ms at 1080p.
- **Sound** through PipeWire, in sync with the picture: the picture stays locked to the display and the sound
  follows it (resampled by at most 1 %, resync after seeks / pauses). Up / Down volume, M mute, `,` / `.` move
  the sound by 10 ms; `--volume`, `--audio-delay`, `--no-audio`. Works with Bluetooth latency (235 ms tested).
- **On-screen controls** (Dear ImGui): control bar with seek bar and volume (hides while playing), settings
  panel (P) for upscaling / frame generation / A/V offset, stats panel (I), key list (F1), Tab hides all.
  Double-click for fullscreen.
- **Open files from the window**: `nitid` without a file shows an open screen (file dialog, or drop a file).

### Changed
- At the end of a video the player stays on the last frame (Replay) instead of quitting; `--exit-at-end` quits.
- `V` cycles the upscaler (VSR / FSR 1 / NIS / off) instead of switching VSR on and off.
- F1 shows the keys in the window instead of printing them.
- Engine API: `seek`, `position`, sound controls, `set_overlay` / `vulkan_device` for app overlays; the Vulkan
  device enables dynamic rendering.

### Fixed
- The display clock started before the first frame after a seek was decoded, so the picture jumped ahead by the
  decoding time (11–38 ms at 1080p) right after a seek.

### Known limits
- Frame generation HIGH is still too slow for one frame per refresh at 165 Hz (next version).
- No HDR output; no screen capture yet. Sound is played only in the window (not by `nitid-cli`).
- A/V sync is measured by Nitid (PipeWire's reported speaker delay vs. the measured display delay); if a device
  reports its delay wrongly, `,` / `.` adjust it.

## [0.1.0] - 2026-11-26

The first runnable Nitid: play a video file with NVIDIA AI upscaling and AI frame generation, paced to the
display, on Linux. Test results: [tests/v0.1](https://github.com/GearHead87/Nitid/blob/main/tests/v0.1/README.md).

### Added
- **`nitid` player** (SDL3 window): plays a video file through AI upscaling (NVIDIA VFX Video Super
  Resolution) and AI frame generation (NVIDIA VFX Video Frame Generation), presented through Vulkan with FIFO
  pacing. Runs at the display's full refresh rate (tested at 165 Hz).
  - Frame generation makes one frame per display refresh by default, or a fixed 2x/3x/4x multiplier.
  - Upscaling quality low/medium/high/ultra; frame generation quality low/medium/high.
  - Keys to switch everything while playing (V/B upscaling, G/H frame gen, 0/2/3/4 multiplier, C scene cuts,
    Space pause, F fullscreen, S/R stats, F1 help).
- **`nitid-cli`**: `info` (GPU, AI effects available, file details) and `bench` (runs the same pipeline
  without a window, reports per-stage timings, can write the result to a video file).
- **Scene-cut detection**: frame generation is not asked to blend across a cut (found 7 of 7 real cuts in the
  Sintel trailer, no false cuts on fades).
- **GPU video path**: NVDEC hardware decoding into Nitid's own CUDA context, GPU colour conversion
  (NV12/P010 to RGBA), and zero-copy sharing between CUDA and Vulkan. 4K60 video plays at 165 fps.
- **Linux release tarball** (`nitid-X.Y.Z-linux-x86_64.tar.gz`) with bundled FFmpeg and SDL3, and
  `nitid-setup-vfx`, which installs NVIDIA's VFX runtime from NVIDIA after you accept its license.
- **Engine library `libnitid`** with a small public C++ API, usable on its own (installs a CMake package).

### Measured (RTX 5080, 165 Hz display)
- AI upscaling: +2 to +9 VMAF over bicubic scaling, 1 to 3.6 ms per source frame.
- AI frame generation: +5 to +10.7 VMAF over frame blending; LOW and MEDIUM keep 165 fps.
- Decoding + colour conversion 8 to 11 times faster on the GPU than on the CPU, VMAF 99.6 against the source.

### Known limits
- Frame generation HIGH takes about 10 ms per frame, too slow for one frame per refresh at 165 Hz (use MEDIUM,
  the default, or a fixed multiplier).
- No audio, no seeking, no on-screen menu and no HDR output yet.
- Needs an NVIDIA RTX GPU; frame generation needs RTX 40 or 50.

[Unreleased]: https://github.com/GearHead87/Nitid/compare/v0.14.0...HEAD
[0.14.0]: https://github.com/GearHead87/Nitid/compare/v0.13.0...v0.14.0
[0.13.0]: https://github.com/GearHead87/Nitid/compare/v0.12.2...v0.13.0
[0.12.2]: https://github.com/GearHead87/Nitid/compare/v0.12.1...v0.12.2
[0.12.1]: https://github.com/GearHead87/Nitid/compare/v0.12.0...v0.12.1
[0.12.0]: https://github.com/GearHead87/Nitid/compare/v0.11.0...v0.12.0
[0.11.0]: https://github.com/GearHead87/Nitid/compare/v0.10.2...v0.11.0
[0.10.2]: https://github.com/GearHead87/Nitid/compare/v0.10.1...v0.10.2
[0.10.1]: https://github.com/GearHead87/Nitid/compare/v0.10.0...v0.10.1
[0.10.0]: https://github.com/GearHead87/Nitid/compare/v0.9.0...v0.10.0
[0.9.0]: https://github.com/GearHead87/Nitid/compare/v0.8.0...v0.9.0
[0.8.0]: https://github.com/GearHead87/Nitid/compare/v0.7.0...v0.8.0
[0.7.0]: https://github.com/GearHead87/Nitid/compare/v0.6.0...v0.7.0
[0.6.0]: https://github.com/GearHead87/Nitid/compare/v0.5.0...v0.6.0
[0.5.0]: https://github.com/GearHead87/Nitid/compare/v0.4.0...v0.5.0
[0.4.0]: https://github.com/GearHead87/Nitid/compare/v0.3.0...v0.4.0
[0.3.0]: https://github.com/GearHead87/Nitid/compare/v0.2.0...v0.3.0
[0.2.0]: https://github.com/GearHead87/Nitid/compare/v0.1.0...v0.2.0
[0.1.0]: https://github.com/GearHead87/Nitid/releases/tag/v0.1.0
