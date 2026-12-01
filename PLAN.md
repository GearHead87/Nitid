# Nitid: Plan

A new **Linux-only** real-time video enhancer. It is not a port of
[Veyra](https://github.com/Likely7/Veyra-NRVideo). It reuses Veyra's approach and some of its
shader logic, and runs on NVIDIA's Linux SDKs.

## Status

| Step | State |
|---|---|
| Name, plan, repo | ✅ Done |
| Project setup: engine + GUI + CLI layout, CMake build, install/package files | ✅ Done (placeholder code; combined and standalone builds tested) |
| Phase 0: feasibility tests | ✅ Mostly done (2026-11-23): plan in [tools/spikes/TESTPLAN.md](tools/spikes/TESTPLAN.md), results in [tools/spikes/README.md](tools/spikes/README.md). Waiting on the user: G1–G5 (game results). M5 (v4l2loopback) done in 0.8. Postponed: HDR (M3, H1, V4 viewing). Skipped: capture card (M6, S8). |
| **Nitid 0.1 (minimum version)** | ✅ Done (2026-11-26): file → NVDEC + GPU colour conversion → VFX VSR → VFX frame generation → window at the display refresh; `nitid-cli info/bench`. Tests: [tests/v0.1/README.md](tests/v0.1/README.md). Architecture: [docs/architecture.md](docs/architecture.md). |
| Linux releases | ✅ Done (2026-11-26): tarball with bundled FFmpeg/SDL3 + `nitid-setup-vfx`, GitHub Actions CI and tag-driven releases with changelog. [docs/releasing.md](docs/releasing.md), tests: [tests/release/README.md](tests/release/README.md). |
| Nitid 0.2 (Phase 1 rest) | ✅ Done (2026-11-26): FSR 1 / NIS, frame-exact seeking, sound with A/V sync (PipeWire), on-screen controls (ImGui). Tests: [tests/v0.2/README.md](tests/v0.2/README.md). |
| Nitid 0.3 (Phase 2 rest) | ✅ Done (2026-11-26): render-ahead worker with frame-gen pacing (HIGH smooth at 165 Hz), compare view, optional VFX clean-up. TrueHDR waits for HDR output. Tests: [tests/v0.3/README.md](tests/v0.3/README.md). |
| Nitid 0.4 (Phase 3) | ✅ Done (2026-11-27): live input from PipeWire, screen capture through the portal (DMA-BUF, 165 fps, 22 ms capture → screen), low-latency and smooth live modes. Capture card skipped (no device). Tests: [tests/v0.4/README.md](tests/v0.4/README.md). |
| Nitid 0.5 (Phase 4) | ✅ Done (2026-11-28): DLSS Super Resolution (presets, DLAA, up to 3x) and DLSS Frame Generation (full / lite, 2x–6x) natively, motion vectors from hardware optical flow, DLSS code in a separate module (`libnitid-dlss.so`), `nitid-setup-dlss`. On compressed video both stay below VSR / VFX in quality; DLSS-G lite is the cheap high-multiplier option. The shader optical-flow fallback was dropped (every DLSS-capable GPU has the flow engine). DLSS 5 (neural rendering) is not available on Linux (spike S10). Tests: [tests/v0.5/README.md](tests/v0.5/README.md). |
| Nitid 0.6 (DLSS 5) | ✅ Done (2026-11-29): DLSS Neural Rendering as an "Enhance" stage (styles, intensity, placement before / after upscaling), running NVIDIA's Windows DLL in a MinGW-built helper under the user's Steam Proton (Vulkan all the way, frames through a `/dev/shm` file without CPU copies). 4.8 ms per 1080p frame; works with every upscaler, both frame generators and screen capture. The DLL is user-supplied (`nitid-setup-dlss5`). Spikes S11, S12; tests: [tests/v0.6/README.md](tests/v0.6/README.md). |
| Nitid 0.7 (DLSS 5 layers) | ✅ Done (2026-11-29): up to 4 DLSS 5 layers (Veyra-style stacking) in one helper round trip, each with model controls (style, intensity, local tone, local structure, skin) and mix controls (strength, brightness / colour change; a compute shader in the helper). One layer = 0.6.0 bit for bit; +4.3 ms and ~400 MB per extra layer at 1080p. Screen capture asks which screen or window every time (W / "Change..." to switch). Tests: [tests/v0.7/README.md](tests/v0.7/README.md). |
| Nitid 0.8 (Phase 5) | ✅ Done (2026-11-29): picture adjustments (FXAA, RCAS sharpening, colour, 3D LUT), presets (`--preset`, panel, `nitid-cli presets`), configurable keys (keys.conf), `nitid-cli export` (NVENC HEVC / H.264 / AV1, sound copied sample-exact, 20x real time at 1080p), recording in the player (F9, sound in sync, pause-aware), virtual camera (v4l2loopback, 60 fps, also from screen capture). Spike M5 done. Postponed by the user: gamepad, Arch package, Phase 6. Tests: [tests/v0.8/README.md](tests/v0.8/README.md). |
| Nitid 0.9 (Phase 7, part 1) | ✅ Done (2026-11-29): shared app core (`apps/core`: Player, options, keys, stats text) used by `nitid`, identical to 0.8.0 (help, keys, window images bit for bit, scripted run); engine texture output (`attach_texture_output`, `render_texture_frame`); spike Q1: Qt Quick on Nitid's Vulkan device, picture bit for bit = `nitid`, 165 fps at 165 Hz with and without frame gen. Tests: [tests/v0.9/README.md](tests/v0.9/README.md), [Q1](tools/spikes/q1-qt-quick/NOTES.md). |
| Nitid 0.10 (Phase 7, part 2) | ✅ Done (2026-11-30): `nitid-qt`, a Qt Quick interface with the same features as `nitid` (same options, keys, presets; picture bit for bit, same scripted behaviour and timing); Qt 6.12.1 bundled in the tarball; Arch build from source in CI (also builds nitid-qt against Arch's Qt). Tests: [tests/v0.10/README.md](tests/v0.10/README.md). |
| Nitid 0.11 (subtitles) | ✅ Done (2026-11-30): subtitles in both players: the video's tracks (SRT, ASS/SSA, WebVTT, mov_text, PGS, VobSub, DVB; fonts the file carries) and external files (auto-loaded beside the video, dialog, drag and drop; UTF-8 / UTF-16 / chosen encoding), drawn with libass after upscaling and frame generation at the window's resolution; Subtitles button and panel (track, delay, font, size, colours, outline / shadow / box, height, black bars, ASS style, encoding, languages); keys J / Y / - / = / T; preferred languages, default and forced tracks; subtitles.conf; burnt into recordings / the camera (option) and `nitid-cli export --sub`. libass, FriBidi, HarfBuzz bundled. Tests: [tests/v0.11/README.md](tests/v0.11/README.md). |
| Nitid 0.12 (playback speed) | ✅ Done (2026-12-01): 0.25x to 4x for files in both players (speed button and menu, keys 8 / 9 / Backspace, `--speed`, title); display clock and frame planner at the speed, frame generation fills slow motion, sound pitch kept with SoundTouch (bundled), A/V sync scaled; recordings stay in video time. Tests: [tests/v0.12/README.md](tests/v0.12/README.md). |
| Later | Everything left out of the earlier phases is listed under [To do later](#to-do-later). |

## To do later

Things left out of the phases so far, so nothing is lost. None is being worked on; each needs the user's go-ahead.

**Postponed or skipped by the user**

| Item | From | Notes |
|---|---|---|
| Gamepad control | Phase 5 (0.8) | SDL3 gamepad buttons → the same actions as keys.conf (play / pause, seek, presets, record, camera). |
| Arch package | Phase 5 (0.8) | `packaging/arch/PKGBUILD` (AUR); NVIDIA's runtimes downloaded at install like `nitid-setup-vfx`. Could also ship a `modprobe.d` / `modules-load.d` file so v4l2loopback loads at boot, and a polkit action + fixed helper (`/usr/lib/nitid/`) so the camera prompt says "Nitid needs to load the virtual camera driver" instead of the raw `modprobe` line (0.10.2 uses pkexec directly, which a tarball can do). |
| Moonlight and PS5 / Xbox Remote Play inputs | Phase 6 | moonlight-common-c, chiaki-ng: stream frames straight into the pipeline. |
| Live subtitle translation | Phase 6 | whisper.cpp. |
| Separate packages (`libnitid`, `nitid`, `nitid-cli`) | Phase 6 | Only if needed; today they ship together. |

**Left out while building (smaller gaps)**

| Item | From | Why it was left out | Size |
|---|---|---|---|
| SMAA anti-aliasing | Phase 5 (0.8) | FXAA covered the need. SMAA is three passes plus two lookup tables from the reference code (MIT). Keeps text and fine detail sharper than FXAA. Goes in as `AntiAlias::Smaa` / `aa=smaa`. | ~1 day |
| Keys with modifiers (`Ctrl+K`, `Alt+…`, `Shift+…`) | Phase 5 (0.8) | No default key needed one. KeyMap matches plain keys only; needs parsing, modifier matching, and the F1 list / `--keys` output. | ~½ day |
| Recording a file across a seek | Phase 5 (0.8) | A seek ends the recording, because the copied sound must stay continuous. Would need sound re-encoding or a new segment per seek. | medium |
| Sound with screen capture | Phase 3 (0.4) | Live input is video only (no sound capture, so recordings of it have no sound). PipeWire can capture the desktop's sound. | medium |
| Frame generation HIGH misses some refreshes | Phase 2 (0.3) | 0–50 missed in 12 s at 165 Hz when a ~10 ms generation burst holds the GPU at the wrong moment; MEDIUM (the default) is clean. | investigation |

**Waiting on hardware or a later decision**

| Item | From | Notes |
|---|---|---|
| HDR: TrueHDR + HDR10 output | Phase 0 / Phase 2 (0.3) | VFX TrueHDR runs (1.1 ms at 4K, spike V4) but HDR output (spikes M3, H1) and viewing were postponed. Last Veyra feature Nitid lacks. |
| Capture card input | Phase 0 / Phase 3 (0.4) | Spikes M6, S8 skipped: no capture card to test with. |

**Waiting on the user**

| Item | Notes |
|---|---|
| G1–G5 (game results) | Spikes run by the user, results not reported yet ([tools/spikes/README.md](tools/spikes/README.md)). |
| License | ✅ **MIT** (2026-12-01, [LICENSE](LICENSE)). Nitid reuses no Veyra code; MIT also sits well with the NVIDIA SDK code in the DLSS module and the LGPL libraries the tarball bundles. |

## Phase 0 findings (what changed in the plan)

Everything the plan depends on works on the target machine (RTX 5080, driver 620.73, KDE Wayland):

| Module | Verdict | Key numbers |
|---|---|---|
| GPU decode (Vulkan Video / NVDEC) | ✅ | 4K: 380–520 fps (M2) |
| NVENC recording | ✅ | 4K60 HEVC/AV1 p5 ~135 fps (M1) |
| VFX VSR upscaling | ✅ **default upscaler** | 1080p→4K HIGH 2.9 ms; +1.1–1.4 dB / +6–8 VMAF over Lanczos (V1, V5) |
| VFX frame generation | ✅ **default frame generator** | 1440p MEDIUM 1.7 ms/frame; best quality on video at 2x–6x (V3, S3, F1) |
| VFX TrueHDR | ✅ runs (viewing postponed) | 4K 1.1 ms (V4) |
| VFX denoise / deblur | ⚠️ optional only | don't fix heavy blocking; deblur worsens it (V2) |
| Vulkan ↔ CUDA ↔ VFX zero-copy | ✅ | +0.2–0.4 ms over VSR alone, bit-identical output (S5) |
| DLSS SR (native Vulkan NGX) | ✅ | 0.44–0.62 ms to 1080p; needs jitter to add detail (S2) |
| DLSS-G (native, 2x–6x) | ✅ works | ~1 ms first frame, ~0.4 ms each extra at 1080p (S3) |
| Veyra-style DLSS-G on video (optical flow → MVs) | ⚠️ works, no quality gain | estimated MVs ≤ zero MVs; VFX VFG better (F1) |
| `VK_NV_optical_flow` | ✅ | sub-pixel; 1080p 4x4 grid 0.54–0.75 ms (S4) |
| PipeWire screen capture → Vulkan DMA-BUF | ✅ | zero-copy, 0.4–0.6 ms import, restore token (S6, M4) |
| Display pacing (FIFO, 165 Hz) | ✅ | 6.061 ± 0.027 ms; present_timing can't schedule (S7) |

Plan changes:

1. **Frame generation default = VFX VFG** (MEDIUM for 60 fps sources, HIGH for films), with Nitid's
   own shot-change detection (VFX's automatic detection misfires on fast motion, V3).
2. **Phase 4 shrinks:** DLSS-G on video stays an *optional* mode, mainly **DLSS-G lite + optical flow**
   as a very cheap high-multiplier option (F1). Full Veyra-style DLSS is no longer a headline feature.
3. **Motion-vector convention for DLSS-G:** pixels, `mvecScale = 1`, optical flow input = current frame,
   reference = previous frame (F1). DLSS SR jitter must be passed negated (S2).
4. **Pick the NVIDIA GPU explicitly** (this machine also has an AMD iGPU; M2, S1).
5. **Pacing:** output at the display refresh with FIFO and choose the frame per vblank; VRR and
   fullscreen to be tested in Phases 1–3 (S7).

## Nitid 0.1 findings

The minimum version covers parts of Phases 1 and 2 (file playback, VSR, frame generation, stats, CLI bench).
What testing it changed or confirmed:

| Finding | Effect on the plan |
|---|---|
| VSR +2–9 VMAF over bicubic, frame gen +5–10.7 VMAF over blending on whole clips (04) | Defaults confirmed: VSR HIGH, frame gen MEDIUM |
| Frame gen "per refresh" (S9's Timestep mode) gives true 165 fps from 24/60 fps video (03) | Default multiplier = one frame per display refresh |
| Frame gen HIGH (9.7 ms) can't keep 165 Hz inside the render loop (03) | Move VSR and frame gen to a worker that runs ahead of the display (new task, before Phase 3) |
| VFX SDK needs a blocking CUDA stream (02) | Rule in docs/architecture.md; S5/S9 notes corrected |
| One present queued ahead locks at 2/3 of 165 Hz on KDE Wayland (01) | Two queued (+6 ms delay); revisit for low-latency live mode |
| GPU colour conversion makes 4K60 smooth and decoding 8–11x faster (05) | Done; Vulkan Video decode no longer needed for speed |
| Own scene-cut detector (histogram + thumbnail, sudden-jump rule) finds 7/7 cuts (04, 05) | Kept; VFX automatic detection stays off |

## 1. Goal

An engine plus two apps that take **a video file, a capture card, or your screen**, and enhance it
live on an RTX GPU:

- AI upscaling (VFX SDK VSR, or DLSS on video the way Veyra does it)
- AI frame generation (VFX SDK, or DLSS Frame Gen up to 6x)
- SDR to HDR
- Shown fullscreen with low lag, and optionally recorded or sent to OBS or Discord

| Component | What it is |
|---|---|
| **libnitid** | The engine: inputs, GPU pipeline, NVIDIA AI effects, display, recording. No UI code. |
| **nitid** | The GUI player you run day to day (SDL3 window + ImGui overlay). |
| **nitid-cli** | No window: export files, benchmarks, virtual camera, automated tests. |

**Target:** Linux (Wayland first, KDE tested), NVIDIA RTX GPUs. Frame generation needs RTX 40 or 50.

## 2. Tech stack

| Layer | Choice | Used in | Why |
|---|---|---|---|
| Language | **C++23** | all | All NVIDIA SDKs, Vulkan and FFmpeg have C/C++ APIs, and Veyra is C++ too |
| Build | CMake + Ninja; **each component is its own CMake project** | all | Build together or separately (see section 6) |
| GPU | **Vulkan 1.3+** with volk and VMA (Vulkan Memory Allocator) | libnitid | Replaces DirectX 12. DLSS has Linux support only through Vulkan. |
| Shaders | HLSL compiled to SPIR-V with **DXC** | libnitid | Lets us reuse Veyra's HLSL compute shaders (color, optical flow, sharpening) with small changes |
| AI upscaling | **NVIDIA VFX SDK**: VideoSuperRes | libnitid | Built for video |
| AI frame gen (video) | **NVIDIA VFX SDK**: VideoFrameGeneration | libnitid | The same SDK Veyra uses for this |
| SDR to HDR | **NVIDIA VFX SDK**: TrueHDR | libnitid | Replaces RTX Video HDR |
| DLSS | **NVIDIA DLSS SDK 310.9.16**: `libnvidia-ngx-dlss.so`, `libnvidia-ngx-dlssg.so` | libnitid | Veyra-style DLSS upscaling and Frame Gen on video |
| Motion estimation | **`VK_NV_optical_flow`** (hardware), with a GPU shader fallback ported from Veyra | libnitid | Motion vectors for DLSS |
| Sharing frames between CUDA and Vulkan | `VK_KHR_external_memory_fd` + `cudaImportExternalMemory` | libnitid | The VFX SDK runs on CUDA, and this avoids copying frames through the CPU |
| Decoding | **FFmpeg** with NVDEC or Vulkan hardware decoding | libnitid | Files, network streams, RTSP |
| Capture card | **V4L2**, with frames passed straight into Vulkan (DMA-BUF) | libnitid | Uses the capture card's own frames without copying them |
| Screen capture | **xdg-desktop-portal + PipeWire** (DMA-BUF) | libnitid | The standard way to capture the screen on Wayland |
| Audio | **PipeWire** | libnitid | Low-latency capture-card audio and keeping sound in sync with video |
| Recording | FFmpeg with **NVENC** (H.264, HEVC, AV1) | libnitid | Records the enhanced output |
| Virtual camera | **v4l2loopback** | libnitid | OBS and Discord can use the enhanced feed |
| Presets / logs | toml++ / spdlog | libnitid | Presets in TOML, shared by both apps |
| Window and input | **SDL3** | nitid | Wayland, Vulkan, fullscreen, gamepads |
| UI | **Dear ImGui** drawn over the video | nitid | Simple, fast, suited to a live tool. A Qt/QML interface can come later. |
| Command line | CLI11 | nitid-cli | Subcommands and flags |
| License | **MIT** (decided 2026-12-01) | all | No Veyra code is reused; GPL would clash with the NVIDIA SDK code in the DLSS module |
| Packaging | Arch `PKGBUILD`: one `nitid` package now, split into `libnitid` / `nitid` / `nitid-cli` later | all | The VFX SDK is downloaded during install, like vsr-player does |

## 3. How frames flow

```
 Input                Prepare              Enhance                     Output
┌────────────┐    ┌──────────────┐    ┌──────────────────────┐    ┌──────────────┐
│ File/FFmpeg│    │ YUV → RGB    │    │ Upscale (choose one):│    │ Vulkan window│
│ Capture    │──▶ │ linear color,│──▶ │  VFX VSR / DLSS SR / │──▶ │ even frame   │
│ PipeWire   │    │ HDR, scaling │    │  NIS / FSR1          │    │ timing, HDR, │
└────────────┘    └──────┬───────┘    │ TrueHDR (optional)   │    │ VRR          │
                         │            │ Sharpen / LUT / color│    ├──────────────┤
                         ▼            │ Frame gen (choose):  │    │ NVENC record │
                  ┌──────────────┐    │  VFX VFG / DLSS-G    │    │ Virtual cam  │
                  │ Optical flow │──▶ │  (motion vectors +   │    └──────────────┘
                  │ NVOF / shader│    │   flat depth)        │
                  └──────────────┘    └──────────────────────┘
        ◀──────────────────────── all inside libnitid ────────────────────────▶

   nitid (GUI): changes settings, reads stats, draws the ImGui overlay through the
                engine's per-frame overlay hook
   nitid-cli:   same settings and stats, no window (export, benchmark, virtual cam)
```

Frames stay on the GPU the whole way. CUDA and Vulkan share memory, so nothing is copied through the CPU.

## 4. Features compared with Veyra

| Veyra (Windows) | Nitid (Linux) | Component | Phase |
|---|---|---|---|
| Video file playback with audio | ✅ FFmpeg + PipeWire | libnitid, nitid | 1 |
| Capture card | ✅ V4L2, with frames passed straight into Vulkan | libnitid | 3 |
| Screen capture / game mode | ✅ PipeWire portal | libnitid | 3 |
| Driver RTX VSR | ➡️ **VFX SDK VSR**, including denoise and deblur modes | libnitid | 2 |
| RTX Video HDR | ➡️ **VFX SDK TrueHDR** | libnitid | 2 |
| Video frame generation (VFX SDK) | ✅ Same SDK, 2–4x | libnitid | 2 |
| DLSS upscaling on video | ✅ Optical flow + flat depth + DLSS SR (presets K, M, L) | libnitid | 4 |
| DLSS Frame Gen on video | ✅ DLSS-G with up to 5 generated frames (6x) | libnitid | 4 |
| FSR / NIS spatial upscaling | ✅ Shaders (MIT license) | libnitid | 1 |
| Sharpening, FXAA/SMAA, 3D LUT, color controls | ✅ Compute shaders | libnitid | 5 |
| Side-by-side original vs. enhanced | ✅ | nitid | 2 |
| Per-stage GPU timing and stats overlay | ✅ Vulkan timestamp queries | libnitid (stats), nitid (overlay) | 1–2 |
| Recording and export | ✅ NVENC | libnitid, nitid-cli | 5 |
| Virtual camera | ✅ v4l2loopback | libnitid, nitid-cli | 5 |
| Presets, hotkeys, gamepad control | ✅ | libnitid (presets), nitid (input) | 5 |
| — (new in Nitid) | Headless benchmarks and automated quality tests | nitid-cli | 1–2 |
| Moonlight / PS5 / Xbox streaming | ⏳ Later: moonlight-common-c, chiaki-ng | libnitid | 6 |
| Real-time subtitle translation | ⏳ Later: whisper.cpp | libnitid | 6 |
| **Not included** | Driver RTX VSR (not on Linux), AMD/Intel AI backends, RTX 30 Frame Gen unlock patches, Windows-specific features | – | – |

## 5. Phases

**Setup (done).** Repo, README, plan, and the three-component layout with a CMake build that works
both combined and per component. The code is placeholders that only prove the apps call the engine.

**Phase 0: Feasibility tests (about 1 week).** Small standalone programs in `tools/spikes/` that each
test one risky piece before we build on it. What works moves into `libnitid` in later phases.
The detailed test plan (games, tools, VFX SDK and C++ spikes) is in
[tools/spikes/TESTPLAN.md](tools/spikes/TESTPLAN.md). The main questions:

1. DLSS upscaling through Vulkan NGX: create the feature on driver 620 and upscale one test image.
2. **DLSS Frame Gen in our own Vulkan app** (the biggest risk). Veyra does this in DirectX 12, but the
   Vulkan version might expect to control the swapchain. If it fails, we use VFX frame generation only.
3. VFX SDK on Linux: run VSR on a Vulkan image shared with CUDA.
4. `VK_NV_optical_flow` on the RTX 5080.
5. Capture card and PipeWire frames passed directly into Vulkan.
6. HDR output on KDE Wayland with NVIDIA.

**Phase 1: Basic player.**
- libnitid: first real public API (engine, settings, stats, overlay hook), Vulkan device, FFmpeg
  file input, color conversion, NIS/FSR1, display with frame timing, PipeWire audio with A/V sync.
- nitid: SDL3 fullscreen window, ImGui controls and stats overlay.
- nitid-cli: `bench` command that runs a file through the pipeline without a window and prints
  per-stage GPU times.

**Phase 2: NVIDIA video AI.** VFX VSR, TrueHDR and frame generation in libnitid; side-by-side
comparison in nitid; quality and timing tests in nitid-cli.

**Phase 3: Live input.** Capture card (V4L2 with audio passthrough), screen capture (PipeWire), and a
low-latency mode with a small frame queue and immediate display.

**Phase 4: Veyra-style DLSS.** Optical flow (NVOF plus the shader fallback), DLSS SR on video, DLSS-G
multi-frame generation, and even frame timing for 2x–6x.

**Phase 5: Output and polish (0.8).** NVENC recording and export (both apps), virtual camera (nitid-cli),
LUT, sharpening, anti-aliasing, presets, hotkeys. Gamepad and the Arch package are postponed.

**Phase 6: Optional extras.** Moonlight and PS5 Remote Play inputs, subtitle translation, and splitting into
separate packages if needed. (The Qt/QML interface moved to Phase 7.)

**Phase 7: A Qt interface (`nitid-qt`, 0.9 and 0.10).** A second desktop app with a Qt Quick (QML) interface,
next to `nitid`, which keeps its Dear ImGui overlay (the light player and the test harness). Both apps get every
feature: new features go into the engine and a shared app core; each app only adds its own controls. A feature
counts as done when it is in both apps.
- **0.9: shared app core + Qt spike.** Move the player logic that is not drawing (opening sources, actions and
  keys, presets, recording / camera toggles, notices, settings options) from `apps/nitid` into a shared library
  (`apps/core`); `nitid` behaves exactly as before (its window tests prove it). Spike Q1: Qt Quick on Vulkan
  sharing Nitid's GPU device, showing the engine's frames, with pacing measured against `nitid` (missed
  refreshes at 165 Hz with frame generation, capture → screen delay). The engine gains an output where Qt owns
  the swapchain.
- **0.10: `nitid-qt`.** `apps/nitid-qt`: QML interface + a thin C++ bridge to the app core, the same features as
  `nitid`, its own tests, and Qt (6.8+) bundled in the Linux tarball (Ubuntu 24.04 has only Qt 6.4).

**Rough time:** Phases 0–3 give a useful app in about 4–6 weeks. Phase 4 adds another 2–4 weeks,
because frame timing and artifact fixes take time. These are estimates.

## 6. Code layout

One repo with three components. Each component is its own CMake project, so it can be built
on its own and later shipped as a separate package. Today they are built and shipped together.

As built in 0.1 (details and where each planned feature goes: [docs/architecture.md](docs/architecture.md)):

```
nitid/
  CMakeLists.txt          combined build (all components)
  libnitid/               engine library → libnitid.so + CMake package "libnitid"
    include/nitid/        public API (the only thing apps may include)
    src/
      engine.cpp   Engine implementation (drives one frame per call)
      core/        log, errors, queue, timing helpers
      gpu/         Vulkan device, CUDA context, Vulkan↔CUDA sharing, embedded CUDA kernels (kernels/*.cu)
      input/       FrameSource: ffmpeg file (now); pipewire screen, v4l2 capture (later); scene cuts
      vfx/         VFX runtime loader, VSR, frame generation (TrueHDR later)
      pipeline/    upscale → frame gen chain, display clock, size maths
      output/      swapchain presenter (NVENC recorder, virtual camera later)
      (later)      audio/, ngx/ (DLSS), motion/ (optical flow), effects/ (NIS, FSR1, LUT, sharpen)
    tests/         unit tests (ctest)
    cmake/         package config template, PTX embedding
  apps/
    nitid/src/            GUI player: app, key bindings, ui/ (stats text now, ImGui later)
    nitid-cli/src/        headless: commands/ (info, bench; export, virtual-camera later), util/
  tests/v0.1/             feature tests of the minimum version (run.sh + NOTES.md per test)
  tests/release/          release tarball tests on a GPU machine
  packaging/linux/        release tarball build (Docker / CI), nitid-setup-vfx, pinned versions
  scripts/                bump-version, check-version, release-notes, media and SDK fetching
  .github/workflows/      ci.yml, release.yml, build-linux.yml
  CHANGELOG.md            per-version changes (top of each GitHub release)
  docs/                   architecture, building, releasing
  tools/spikes/           Phase 0 feasibility programs
```

**Rules**

- `libnitid` has **no UI dependencies** (no SDL, no ImGui). It exposes settings, stats and a
  per-frame overlay hook. Apps change settings and read stats; the engine never includes app code.
- Apps include **only** `libnitid/include/nitid/` and link the `nitid::nitid` target.
- `libnitid` is a shared library with hidden symbol visibility: only `NITID_EXPORT` symbols are
  public, so the API boundary is explicit and safe to package separately.
- While on 0.x, a minor version bump may break the API (`SameMinorVersion` compatibility).

**Building**

```sh
# Everything together (normal development)
cmake -S . -B build -G Ninja && cmake --build build
#   options: -DNITID_BUILD_GUI=OFF  -DNITID_BUILD_CLI=OFF

# Each component separately
cmake -S libnitid -B build-lib -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build-lib && cmake --install build-lib

cmake -S apps/nitid -B build-gui -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX
cmake --build build-gui

cmake -S apps/nitid-cli -B build-cli -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX
cmake --build build-cli
```

In the combined build the apps link the in-tree engine target directly; standalone, they find
the installed engine with `find_package(libnitid)`. Installed binaries locate `libnitid.so`
via `RUNPATH $ORIGIN/../lib`.

**Packaging:** today one package (`nitid`) installs all three. Later it can be split into
`libnitid`, `nitid` (GUI) and `nitid-cli` without moving code. If a component needs its own
repo, `git subtree split --prefix=libnitid` extracts it with history.

## 7. Risks

| Risk | Impact | Fallback |
|---|---|---|
| DLSS-G doesn't work outside a game's swapchain on Vulkan | No DLSS Frame Gen | VFX frame generation (2–4x) |
| VFX SDK on Linux is labelled Early Access (according to vsr-player) and could change | Builds break on updates | Pin a version and check it on startup |
| HDR on NVIDIA + KDE Wayland is still new | No HDR output | SDR output with tone mapping |
| DLSS on video shows artifacts | Worse picture | Use VFX VSR by default and keep DLSS marked experimental |
| Frame generation adds lag | Bad for fast games | Low-latency mode, with frame generation off for competitive play |
| NVIDIA SDK licenses | Limits on sharing the files | Don't bundle the SDKs; download them during install |
| Engine API changes often while features are added | Apps break between versions | Keep all apps in this repo and ship them together until 1.0 |

## 8. Decisions

**Made**

- Name: **Nitid** (see README).
- Layout: one repo, three components (libnitid, nitid, nitid-cli), each buildable on its own,
  shipped together for now.

**Open**

1. ~~**License:**~~ decided: MIT (2026-12-01).
2. **Main use:** capture card (console) or video files first? This decides the order of Phases 1–3.
3. **Capture card model**, if any, so we can test with its formats.

## References

- Veyra (reference design, GPL-3.0): https://github.com/Likely7/Veyra-NRVideo
- NVIDIA DLSS SDK (includes Linux x86_64 libraries): https://github.com/NVIDIA/DLSS
- NVIDIA VFX SDK, Video Super Resolution: https://docs.nvidia.com/maxine/vfx/latest/Filters/VideoSuperResolution.html
- NVIDIA DLSS / Smooth Motion / Reflex on Linux: https://docs.nvidia.com/datacenter/tesla/driver-installation-guide/latest/gaming.html
- vsr-player (VFX SDK on Linux, prior art): https://github.com/zhangmq/vsr-player
