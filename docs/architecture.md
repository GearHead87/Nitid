# Nitid architecture (0.13)

How the code is organised, how a frame moves through it, and where each planned feature plugs in.
For the overall plan see [PLAN.md](../PLAN.md); for build steps see [building.md](building.md).

## Components

| Component | What it is | Depends on |
|---|---|---|
| `libnitid/` | The engine: `libnitid.so` + CMake package `libnitid` (target `nitid::nitid`) | Vulkan, CUDA driver API, FFmpeg, VFX SDK headers (runtime loaded at run time) |
| `libnitid/dlss-module/` | `libnitid-dlss.so`: all DLSS SDK (NGX) code, loaded by libnitid at run time through the C table `src/dlss/plugin_api.h` | DLSS SDK headers + `libnvsdk_ngx.a` (NVIDIA's license, kept out of libnitid) |
| `libnitid/dlss5-helper/` | `nitid-dlss5-helper.exe` + `nvngx.dll`: a Windows program (MinGW) that runs NVIDIA's DLSS Neural Rendering DLL under Proton; talks to libnitid through a shared `/dev/shm` file (`protocol.h`) | Vulkan headers only; at run time Proton and a user-supplied `nvngx_dlssnr.dll` |
| `apps/core/` | Shared player logic for the GUI apps (`nitid_app_core`, static): `Player` (sources, actions, presets, recording / camera, notices, title, terminal output, test hooks), the camera's device setup (`camera_setup`: loads v4l2loopback or adds a "Nitid Camera" device through polkit / pkexec; 0.10.2), subtitles (picking a track: preferred languages, default / forced; files found beside the video; subtitles.conf; 0.11), the playlist (`playlist.*`: the video's folder in natural order, or the files given; the next file at the end; 0.13), resume positions (`resume.*`: `~/.local/state/nitid/resume`; 0.13), the sound track and chapter actions (0.13), the desktop's media controls (`mpris.*`: MPRIS on its own D-Bus thread, libdbus loaded at run time; requests queued for the player's thread; 0.14), the GUI command line, keys.conf, stats text. No drawing | libnitid, SDL3 (key names), CLI11 |
| `apps/nitid/` | GUI player (`nitid`): SDL window + Dear ImGui interface on `apps/core` | apps/core, SDL3, Dear ImGui (downloaded at configure time) |
| `apps/nitid-qt/` | GUI player (`nitid-qt`): Qt Quick (QML) interface on `apps/core`, Qt on the engine's Vulkan device, texture output. `bridge.*`: QML calls queued to Qt's render thread (the thread using the engine), snapshots of the state back to the GUI thread; while Qt doesn't draw the window (minimized), the bridge's own thread renders instead, taking turns with Qt's under a mutex (0.14) | apps/core, Qt 6.7+ (Gui, Qml, Quick, QuickControls2), SDL3 (key codes) |
| `apps/nitid-cli/` | Headless tool (`nitid-cli`) | libnitid, CLI11 |

Each is its own CMake project. The combined build links the in-tree engine; standalone app builds use
`find_package(libnitid)`. Apps see **only** `libnitid/include/nitid/` (hidden symbol visibility).

## Public API (`libnitid/include/nitid/`)

| Header | Contents |
|---|---|
| `nitid.hpp` | Includes everything below |
| `engine.hpp` | `Engine`: create, open a file, seek, sound (volume, mute, A/V offset), settings, stats, window output (`attach_window`, `render_frame`, `set_overlay` + `vulkan_device` for an app-drawn overlay), texture output for an app whose toolkit owns the swapchain (`attach_texture_output`, `texture_image`, `render_texture_frame`; 0.9), headless output (`set_headless_output`, `render_headless`), recording (`start_recording`, NVENC), virtual camera (`start_camera`), test hook `capture_next_window_frame` |
| `settings.hpp` | `Settings` (upscaler, frame gen, DLSS 5 layers, picture adjustments, ...) + name parsing, settings as text, presets |
| `stats.hpp` | `Stats` snapshot: sizes, what is active and why not, rates, counters, per-stage times |
| `source.hpp` | `SourceInfo`, `OpenOptions` |
| `window.hpp` | `WindowTarget` (the app creates the surface for the engine's Vulkan instance), `TextureTarget` / `TextureImage` (texture output), `VulkanDevice`, `OverlayFrame` / `OverlayCallback` |
| `error.hpp` | `nitid::Error` (all API failures; message is user-readable) |
| `version.hpp` | runtime library version |

## Inside libnitid (`libnitid/src/`)

```
engine.cpp            Engine::Impl: owns everything below, drives one frame per call
settings.cpp          to_string / parse helpers, settings as text (presets)
tracks.cpp            sound track and chapter labels, chapter_at (0.13)
presets.cpp           preset files ($XDG_CONFIG_HOME/nitid/presets)
core/                 log (NITID_LOG=debug), errors, BoundedQueue, RunningAverage, cube_lut (.cube 3D LUT files),
                      runtime_search (the folders searched for NVIDIA's runtimes and why each is listed; 0.12.2)
gpu/                  VulkanContext (NVIDIA GPU picked explicitly, dynamic rendering on), CudaContext (UUID-matched,
                      *blocking* stream), interop (Vulkan buffers/semaphores shared with CUDA), Kernels (embedded
                      PTX), SpatialScaler (FSR 1 / NIS), vk_resources (images, command buffer + fence for the
                      pipeline thread's Vulkan work), OpticalFlow (VK_NV_optical_flow -> per-pixel motion vectors)
  kernels/color.cu    NV12/P010 -> RGBA8, luma thumbnail, luma for optical flow, flow grid -> motion vectors
  kernels/scale.cu    FSR 1 EASU + RCAS, NIS NVScaler (CUDA ports of the MIT shaders)
  kernels/adjust.cu   FXAA, colour grading + trilinear 3D LUT (Adjuster: picture adjustments, RCAS for sharpening)
                      (color.cu also: RGBA8 -> NV12 for NVENC, RGBA8 -> YUYV with scale-to-fit for the camera)
audio/                AudioPlayer (own FFmpeg demuxer + decoder thread, PipeWire stream, follows the picture, SoundTouch
                      tempo for playback speed),
                      av_sync.hpp (the resampling controller)
platform/             PipeWire and libdbus loaded at run time (sound, screen capture, portal)
input/                FrameSource interface (next, recycle, seek; live: try_next); FfmpegFileSource (decoder thread,
                      NVDEC + GPU colour conversion, CPU fallback, frame-exact seek); SceneCutDetector;
                      PipeWireCapture (live video: DMA-BUF via Vulkan on a second queue, or shared memory; newest
                      frame only); ScreenCastPortal (desktop portal over D-Bus, restore token)
vfx/                  VFX runtime loader (dlopen; the app's folder or NITID_VFX_DIR only, else per-user copy, next to
                      libnitid, /usr/lib/nitid, developer build), SuperRes (VSR), FrameGen (VFG, Timestep mode)
subtitles/            SubtitleSource (the video's tracks and external files through FFmpeg), SubtitleRenderer (libass /
                      picture subtitles -> one premultiplied RGBA image at the target size; 0.11)
dlss/                 Runtime (finds + loads libnitid-dlss.so and NVIDIA's DLSS runtime, starts NGX on the device),
                      SuperRes (DLSS SR: CUDA buffer -> shared buffer -> Vulkan image -> DLSS -> back), FrameGen
                      (DLSS-G: all frames of a pair in one submission, kept until the pair changes)
dlss5/                Setup (finds the helper, nvngx_dlssnr.dll and Steam's Protons), Client (starts the helper under
                      Proton on a background thread, sends one frame at a time through the shared file), Host (the
                      engine's helper, shared by pipelines, restarted only when frames outgrow it)
pipeline/             Pipeline (upload -> [optical flow] -> VSR / DLSS / FSR / NIS or VFX clean-up -> [DLSS 5, before
                      or after upscaling] -> two-frame ring -> VFX or DLSS frame gen; keeps the
                      original next to each frame in compare mode), RenderAhead (window output: the pipeline on its
                      own thread, frames prepared ahead of the display, frame-gen pacing), frame_layout (size maths),
                      frame_clock (display clock, frame/phase selection)
output/               Presenter interface (0.9) with SwapchainPresenter (own high-priority CUDA stream, FIFO, two
                      presents queued, present-wait stats and display latency, app overlay via dynamic rendering,
                      capture hook) and TexturePresenter (0.9: the same picture into one image the app samples,
                      recorded into the app's command buffer, 4 rotating upload buffers); video_blit (the picture:
                      letterbox + compare split blit, shared by both),
                      SubtitleLayer (draws the subtitle image over the window picture with Vulkan; 0.11),
                      Recorder (NVENC through libavcodec on FFmpeg CUDA frames of Nitid's context, own CUDA stream;
                      sound copied from the file), V4l2Camera (v4l2loopback, YUYV, own CUDA stream, fixed-rate schedule)
third_party/          NIS_Config.h (MIT), license texts of FSR 1 / NIS
tests/ (libnitid/tests) unit tests for the pure logic (ctest)
```

## Frame flow

```
decoder thread                     render-ahead worker                      render thread (app's loop)       display
──────────────                     ───────────────────                      ──────────────────────────       ───────
FFmpeg/NVDEC ─► NV12 (CUDA) ─►     Pipeline::produce(next grid position)    DisplayClock.tick (one refresh)
  kernel: NV12 → RGBA8             │ upload (+ original in compare mode)     RenderAhead::take(position):
  thumbnail → SceneCutDetector     │ VSR / FSR / NIS / clean-up              newest frame reached
  [queue of 4] ──────────────────► │ ring (cur, next) → frame gen            AudioPlayer::sync(clock time)
                                   ▼                                         SwapchainPresenter::present
                                   copy into pool (6 buffers), queue (4) ──►  CUDA copy (own stream) → Vulkan:
                                   grid: refresh × stride | 1/m | 1 frame      blit (or original | Nitid split)
                                   stride from frame cost (≤ 95 % rule)        → overlay (ImGui) → FIFO ─────► 165 Hz
```

- **Position** (in source frames) comes from `DisplayClock`: whole refreshes, follows the wall clock,
  freezes after stalls > 0.25 s. `pick(position, multiplier)` gives the real frame and the phase
  (rounded to k/multiplier, or exact for "per refresh").
- **Frames that fall behind** are skipped *before* upload/VSR (no GPU time spent on frames never shown).
- **Scene cuts**: a cut between `cur` and `next` makes frame gen hold `cur` instead of morphing.
- **Render-ahead** (window output): the worker owns the pipeline between `start` and `stop` (seek, close);
  settings changes are applied by the worker (models load without freezing the window). When frame generation
  costs more than 95 % of a refresh it prepares one frame every `stride` refreshes (tests/v0.3/01).
- **Headless** (`render_headless`): position = n / multiplier, output copied to the caller's buffer; no worker.
- **DLSS** (0.5): frames stay CUDA buffers; DLSS stages copy them into buffers shared with Vulkan, run NGX in one
  submission on the pipeline thread's own Vulkan queue, and copy back (tests/v0.5/02). Motion vectors come from
  the optical flow queue at the source size (current -> previous, pixels). DLSS-G makes whole steps, so the
  render-ahead grid is 1/m with m the largest step not above the refresh rate (tests/v0.5/04).
- **DLSS 5** (0.6): `Pipeline::enhance` sends each real frame (CUDA) to the helper and back, in place: CUDA copies
  it into the shared file's pages (registered for DMA), the helper's GPU reads them directly, runs DLSS NR and
  writes the result back (tests/v0.6/01). It runs on the upscaled frame, or before upscaling when the frame would be
  larger than 1440p or the input is live (tests/v0.6/02, 03). Until the helper is ready, frames pass unchanged.
  - **Layers (0.7):** the helper keeps one NGX feature per layer (up to 4) and runs them back to back in one command
    buffer.
  - **Mix:** after a layer whose mix isn't 1/1/1, a compute shader (`mix.comp`, SPIR-V committed as `mix.spv.inc`, set through
    push descriptors) writes `input + strength * (light * Δluma + colour * Δcolour)` back into the input image.
    Otherwise the output image simply becomes the next input.
  - **Cost:** one transfer per frame whatever the number of layers (tests/v0.7/02).
- **Picture adjustments** (0.8): `Pipeline::upload` ends with the Adjuster on the work-size frame (after DLSS 5), so
  frame generation works on adjusted frames. Changing only `Settings::adjust` skips the rest of `configure()`
  (sliders don't restart VSR / DLSS / DLSS 5 history) (tests/v0.8/01).
- **Recording / export / camera** (0.8): output sinks on the frame actually produced or shown.
  - **Export:** headless, constant rate (n / fps).
  - **Recording:** window output, variable rate timed by the video's position, so a pause adds nothing and the copied sound stays exact; a seek ends it.
  - **Live input:** timed by arrival.
  - **Camera:** timed by the wall clock, at most 60 fps, keeps sending while paused.
  - **Own CUDA streams:** both sinks use their own CUDA stream, so the render thread never waits for the pipeline thread's GPU work
    (tests/v0.8/04–06).
- **Live input** (screen capture, `open_pipewire`): no render-ahead (a frame can't be prepared before it
  arrives). Each refresh `Pipeline::produce_live` takes the newest captured frame and either shows it (low
  latency) or generates the moment one frame interval ago between the last two (smooth) (tests/v0.4).
- **Sound follows the picture**: the picture is locked to the display; each frame tells the AudioPlayer when it
  will be on screen (measured present-to-screen time), the PipeWire callback knows when its buffer will be
  heard, and the player resamples by ≤ 1 % or resyncs on jumps (tests/v0.2/03).
- **Seek**: the decoder seeks to the keyframe before the target and drops earlier frames before colour
  conversion; the display clock restarts when the first frame is ready (tests/v0.2/02).

## Rules learned the hard way (keep them)

1. **VFX SDK: use a blocking CUDA stream** (`CU_STREAM_DEFAULT`). With a non-blocking stream, VSR returned
   the previous frame and timings were too low (tests/v0.1/02).
2. **Test with changing frames.** A constant test image hides ordering bugs (spike S5 missed the above).
3. **FFmpeg decodes into our CUDA context and stream** (`av_hwdevice_ctx_alloc` + `cuda_ctx` + `stream`),
   so kernels are ordered after FFmpeg's copies (tests/v0.1/05).
4. **Two presents queued ahead** on KDE Wayland; one locked into 2/3 of the refresh rate (tests/v0.1/01).
5. **Load the VFX runtime with all its libraries preloaded** (dependencies, `libnvVFX*`, `libnvidia-ngx-*`),
   like NVIDIA's Python loader; then no `LD_LIBRARY_PATH` is needed.
6. **Score videos by frame number**, not timestamp (Matroska stores whole milliseconds; tests/v0.1/04).
7. **Compare upscalers against bicubic *inside* Nitid**: the 8-bit RGB working format alone caps PSNR at
   ~44.8 dB against the YUV source (tests/v0.2/01).
8. **Start clocks when the first frame is ready**, not when a seek is asked for (tests/v0.2/03).
9. **Run-time loaded libraries** (VFX, PipeWire) are only used through function tables; libnitid links with
   `--no-undefined` to catch slips.
10. **The presenter never waits on the pipeline's stream**: it has its own (highest-priority) CUDA stream; the
    pipeline's stream is lowest priority (tests/v0.3/01).
11. **Ignore warm-up frames when measuring cost** (decoder start, first model runs: 30–50 ms) (tests/v0.3/01).
12. **DLSS-G frames of a pair are generated in order, all at once** (NVIDIA's rule: index 1..n per new frame);
    a seek / skipped pair primes it with the older frame and a reset (tests/v0.5/04).
13. **DLSS without motion vectors smears video**; with optical flow only preset M improves, and DLAA gets worse
    with them (tests/v0.5/02, 03). Measure each preset; NVIDIA's defaults are tuned for games.
14. **Pair frames by number with one time base** in quality scripts (`settb=AVTB,setpts=N*40000`), and average
    per-frame PSNR for generated frames (held frames at cuts dominate an MSE average) (tests/v0.5/02, 04).
15. **DLSS 5 runs in a separate Windows process under Proton** (`dlss5-helper/`): NVIDIA ships it only as a Windows
    DLL. The DLL accepts calls only from a module named `nvngx.dll`, found from the return address, so the helper's
    caller module has that name and is built without tail calls (spike S11). Frames go through a `/dev/shm` file
    that both GPUs map (host-pointer import in the helper, CUDA DMA in Nitid); Wine gives no fd for shared GPU memory
    (S12). The model settings are read when a layer's effect is created: changing one re-creates that layer's effect
    (the other layers keep theirs). A layer's GPU timestamps are written even when it is skipped: reading query
    results waits for every query in the range (tests/v0.7/02).
16. **Output sinks get their own CUDA stream** (recorder, camera): converting on the shared stream would make the
    render thread wait for the pipeline thread's work (DLSS 5, VSR) (tests/v0.8/05, 06).
17. **Measure a copied sound from time 0** (`aresample=first_pts=0`): decoded PCM otherwise starts at the first
    packet, up to one AAC frame after the cut, and looks early (tests/v0.8/04).

## Where planned features go

| Feature (PLAN phase) | Where | Notes |
|---|---|---|
| Audio + A/V sync (1) | ✅ 0.2: `libnitid/src/audio/` | the picture leads, the sound follows (resampling) |
| ImGui overlay (1) | ✅ 0.2: `apps/nitid/src/ui/` + `Engine::set_overlay` | dynamic rendering after the blit |
| NIS / FSR 1 (1) | ✅ 0.2: `gpu/spatial_scaler.*`, `kernels/scale.cu` | CUDA ports; NIS ≤ 2x |
| Presets, hotkeys (5) | ✅ 0.8: `settings.cpp` / `presets.cpp` (key = value files), `apps/core/src/key_bindings.*` (keys.conf; in `apps/nitid/src` until 0.9) | gamepad: postponed (SDL3 gamepad → the same actions) |
| Picture adjustments (5) | ✅ 0.8: `gpu/adjuster.*`, `kernels/adjust.cu` | FXAA, RCAS, colour, 3D LUT; SMAA not done |
| TrueHDR / HDR output (2, postponed) | `vfx/true_hdr.*`; HDR10 swapchain in `output/` | Settings gains HDR fields |
| Screen capture (3) | ✅ 0.4: `input/pipewire_capture.*`, `input/screencast_portal.*` | DMA-BUF → Vulkan → CUDA, 0.33 ms per 1440p frame |
| Capture card (3) | `input/v4l2_source.*` implementing `FrameSource` | skipped for now (no card) |
| Low-latency live mode (3) | ✅ 0.4: `Settings::live_mode`, `Pipeline::produce_live` | low latency = newest frame; smooth = frame gen one frame back |
| DLSS SR / DLSS-G + optical flow (4) | ✅ 0.5: `dlss-module/`, `src/dlss/`, `gpu/optical_flow.*` | below VSR / VFX on compressed video; cheap high multipliers |
| DLSS 5 neural rendering | ✅ 0.6: `dlss5-helper/` (Windows helper under Proton), `src/dlss5/` | native `dlss-module/` route when NVIDIA ships `libnvidia-ngx-dlssnr.so` (S10) |
| VSR / frame gen off the render thread | ✅ 0.3: `pipeline/render_ahead.*` | frame gen HIGH smooth at 165 Hz (stride 2) |
| Side-by-side comparison (2) | ✅ 0.3: pipeline keeps originals, presenter split blit | UI draws the line |
| NVENC recording / export (5) | ✅ 0.8: `output/recorder.*`; `nitid-cli export`; player F9 | `bench -o` keeps its ffmpeg pipe (lossless test output) |
| Virtual camera (5) | ✅ 0.8: `output/v4l2_camera.*`; `nitid-cli camera`; player `--camera` / F10 | needs v4l2loopback loaded (root, once per boot); since 0.10.2 the players load it on F10 after the desktop's password prompt (polkit) |
| Sound tracks, chapters (0.13) | ✅ `FfmpegFileSource::audio_tracks / chapters` (chapter times minus the video's start), `Engine::select_audio_track` (a new `AudioPlayer` on that stream at the picture's position), `RecorderConfig::audio_stream` (recordings and exports copy the chosen track with its language tag) | `apps/core`: key A, `;` / `'`, `--audio-track`; the language chosen is kept for the next file |
| Playlist, resume (0.13) | ✅ `apps/core/src/playlist.*`, `resume.*`, `Player::open_file / open_files / play_index / step_file`, the next file in `Player::after_render` | both players: `|<` `>|`, the Playlist panel (F6), chapter marks on the seek bar, the Audio menu |
| Desktop media controls (0.14) | ✅ `apps/core/src/mpris.*`: `org.mpris.MediaPlayer2.nitid.instance<pid>`, its own connection and thread (answers while the window isn't drawn); `Player::publish_mpris` / `run_mpris_commands` in `before_render` | both players (`Player::enable_mpris`), `--no-mpris` |
| Start-up errors (0.14.1) | ✅ `apps/core/src/fatal_error.*`: `report_fatal()` from both players' `main()` (every exception; nitid-qt keeps a render thread's error in `Bridge::fatal_error()` and quits) | printed always; SDL's message box only without a terminal (stdin and stderr not a tty) |
| Playback speed (0.12) | ✅ `Engine::set_speed`: `DisplayClock::tick(..., speed)`, the render-ahead step (frames per refresh) scaled, `AudioPlayer::set_speed` (SoundTouch tempo before the ring; one ring sample = speed / 48000 s of the file) | SoundTouch (bundled) |
| Subtitles (0.11) | ✅ `subtitles/` (tracks from the video demuxer + external files through FFmpeg, libass / picture subtitles -> one premultiplied RGBA image), `output/subtitle_layer.*` (drawn over the window picture with Vulkan, after upscaling and frame generation), CUDA blend for recordings / camera / export | libass, FriBidi, HarfBuzz (bundled), fontconfig + FreeType (host) |
| Arch package (5) | ✅ 0.12.1: `packaging/arch/aur/` (`nitid-bin`, `nitid` split into `libnitid` / `nitid` / `nitid-qt` / `nitid-cli`, `nitid-vfx-runtime`, `nitid-dlss-runtime`), published by `.github/workflows/aur.yml` | the runtime packages install into `/usr/lib/nitid`; since 0.12.2 Nitid depends on both |
| Finding NVIDIA's runtimes (0.12.1, 0.12.2) | ✅ `core/runtime_search.hpp`, `vfx/vfx_api.cpp`, `dlss/runtime.cpp`, `dlss5/setup.cpp`; `Capabilities::*_dir` / `*_found_by` | `nitid-cli info` shows the folder and why; the search order is in [building.md](building.md) |
| Shared app core (7) | ✅ 0.9: `apps/core/` (`Player`, `parse_app_options`, keys, stats text) | `nitid` identical to 0.8.0 (tests/v0.9/01) |
| Qt Quick interface (7) | ✅ 0.9: engine texture output (`output/texture_presenter.*`, spike Q1); 0.10: `apps/nitid-qt/` | Qt adopts the engine's instance + device; engine calls on Qt's render thread; tarball bundles Qt 6.12.1 |
| More CLI commands | `apps/nitid-cli/src/commands/<name>.cpp` + register in `commands.hpp` | one file per subcommand |
