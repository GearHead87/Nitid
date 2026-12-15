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
| Nitid 0.8 (Phase 5) | ✅ Done (2026-11-29): picture adjustments (FXAA, RCAS sharpening, colour, 3D LUT), presets (`--preset`, panel, `nitid-cli presets`), configurable keys (keys.conf), `nitid-cli export` (NVENC HEVC / H.264 / AV1, sound copied sample-exact, 20x real time at 1080p), recording in the player (F9, sound in sync, pause-aware), virtual camera (v4l2loopback, 60 fps, also from screen capture). Spike M5 done. Postponed by the user: gamepad, Arch package (done later, in 0.12.1), Phase 6. Tests: [tests/v0.8/README.md](tests/v0.8/README.md). |
| Nitid 0.9 (Phase 7, part 1) | ✅ Done (2026-11-29): shared app core (`apps/core`: Player, options, keys, stats text) used by `nitid`, identical to 0.8.0 (help, keys, window images bit for bit, scripted run); engine texture output (`attach_texture_output`, `render_texture_frame`); spike Q1: Qt Quick on Nitid's Vulkan device, picture bit for bit = `nitid`, 165 fps at 165 Hz with and without frame gen. Tests: [tests/v0.9/README.md](tests/v0.9/README.md), [Q1](tools/spikes/q1-qt-quick/NOTES.md). |
| Nitid 0.10 (Phase 7, part 2) | ✅ Done (2026-11-30): `nitid-qt`, a Qt Quick interface with the same features as `nitid` (same options, keys, presets; picture bit for bit, same scripted behaviour and timing); Qt 6.12.1 bundled in the tarball; Arch build from source in CI (also builds nitid-qt against Arch's Qt). Tests: [tests/v0.10/README.md](tests/v0.10/README.md). |
| Nitid 0.10.1, 0.10.2 (fixes) | ✅ Done (2026-11-30): 0.10.1: `nitid-qt` no longer freezes after switching to fullscreen and back, and its controls follow the mouse. 0.10.2: the virtual camera sets itself up (the desktop's password prompt loads v4l2loopback, or adds a "Nitid Camera" device next to OBS's). Tests: [tests/v0.10/README.md](tests/v0.10/README.md). |
| Nitid 0.11 (subtitles) | ✅ Done (2026-11-30): subtitles in both players: the video's tracks (SRT, ASS/SSA, WebVTT, mov_text, PGS, VobSub, DVB; fonts the file carries) and external files (auto-loaded beside the video, dialog, drag and drop; UTF-8 / UTF-16 / chosen encoding), drawn with libass after upscaling and frame generation at the window's resolution; Subtitles button and panel (track, delay, font, size, colours, outline / shadow / box, height, black bars, ASS style, encoding, languages); keys J / Y / - / = / T; preferred languages, default and forced tracks; subtitles.conf; burnt into recordings / the camera (option) and `nitid-cli export --sub`. libass, FriBidi, HarfBuzz bundled. Tests: [tests/v0.11/README.md](tests/v0.11/README.md). |
| Nitid 0.12 (playback speed) | ✅ Done (2026-12-01): 0.25x to 4x for files in both players (speed button and menu, keys 8 / 9 / Backspace, `--speed`, title); display clock and frame planner at the speed, frame generation fills slow motion, sound pitch kept with SoundTouch (bundled), A/V sync scaled; recordings stay in video time. Tests: [tests/v0.12/README.md](tests/v0.12/README.md). |
| Nitid 0.12.1 (AUR packages) | ✅ Done (2026-12-01): the Arch package postponed in 0.8. On the AUR: `nitid-bin` (the release, prebuilt), `nitid` (built from source, split into `libnitid` / `nitid` / `nitid-qt` / `nitid-cli`), `nitid-vfx-runtime` and `nitid-dlss-runtime` (NVIDIA's runtimes, downloaded from NVIDIA during install into `/usr/lib/nitid`); published by the release workflow after a build, namcap and clean-install test. Also the app icon, the MIT license, app menu entries (`nitid.desktop`, `nitid-qt.desktop`), and runtimes found in `/usr/lib/nitid`. Tests: [tests/v0.12/02](tests/v0.12/02-aur-packages/NOTES.md). |
| Nitid 0.12.2 (finding the runtimes) | ✅ Done (2026-12-02): `nitid-bin` and `nitid` depend on `nitid-dlss-runtime` too; `nitid-cli info` shows each NVIDIA runtime's folder and why it was used; a missing runtime's message names the AUR package and the setup script and lists the folders searched (wrapped tooltips in both players); `NITID_VFX_DIR` means only that folder, like `NITID_DLSS_DIR`. Tests: [tests/v0.12/03](tests/v0.12/03-runtime-messages/NOTES.md). |
| Nitid 0.13 (everyday player) | ✅ Done (2026-12-11): in both players: the playlist (the video's folder in episode order, or the files / folders given, or several files dropped; the next file plays by itself; F7 / F8, the Playlist panel), resume where you left off (`~/.local/state/nitid/resume`; finished or barely-started files start at 0; Home), choosing the sound track (A, the Audio menu, `--audio-track`; the language kept for the next file; recordings and `nitid-cli export --audio-track` copy it), chapters (`;` / `'`, seek bar marks, the list). Tests: [tests/v0.13/README.md](tests/v0.13/README.md). |
| Nitid 0.14 (desktop media controls, user guide) | ✅ Done (2026-12-12): both players are MPRIS media players (the desktop's media widget and lock screen show the title, length and position; play / pause / stop / seek / previous / next / volume / speed from there, headphone buttons and media keys; `--no-mpris`); [docs/user-guide.md](docs/user-guide.md) (good settings per kind of video, what each setting does, is the GPU keeping up, troubleshooting; also in the tarball). Fixed: `nitid-qt` froze while minimized and stayed silent afterwards (also in 0.13.0). Tests: [tests/v0.14/README.md](tests/v0.14/README.md). |
| Nitid 0.14.1 (start-up errors) | ✅ Done (2026-12-15): a player that can't start (no NVIDIA driver, the driver updated without a restart, Vulkan or CUDA not working) or whose GPU fails while playing shows a message box with the reason and the fix when started without a terminal (the app menu, a file manager); plainer driver messages; a missing file opens the player, which says so. Tests: [tests/v0.14/03](tests/v0.14/03-error-popup/NOTES.md). |
| Later | Everything left out of the earlier phases is listed under [To do later](#to-do-later). |

## To do later

Things left out of the phases so far, so nothing is lost. None is being worked on; each needs the user's go-ahead.

**Postponed or skipped by the user**

| Item | From | Notes |
|---|---|---|
| Gamepad control | Phase 5 (0.8) | SDL3 gamepad buttons → the same actions as keys.conf (play / pause, seek, presets, record, camera). |
| Moonlight and PS5 / Xbox Remote Play inputs | Phase 6 | moonlight-common-c, chiaki-ng: stream frames straight into the pipeline. |
| Live subtitle translation | Phase 6 | whisper.cpp. |

**Done since** (kept here so the history is clear)

| Item | From | Done in |
|---|---|---|
| Arch package | Phase 5 (0.8) | ✅ 0.12.1: the AUR packages (`nitid-bin`, `nitid`, the two runtime packages), `packaging/arch/aur/` |
| Separate packages (`libnitid`, `nitid`, `nitid-cli`) | Phase 6 | ✅ 0.12.1, on the AUR: `nitid` is split into `libnitid` / `nitid` / `nitid-qt` / `nitid-cli`. The tarball and `nitid-bin` still ship everything together. |
| License (was waiting on the user) | Decisions | ✅ **MIT** (2026-12-01, [LICENSE](LICENSE)). Nitid reuses no Veyra code; MIT also sits well with the NVIDIA SDK code in the DLSS module and the LGPL libraries the tarball bundles. |
| Playlist / next file | Suggested 2026-12-11 | ✅ 0.13: the video's folder in episode order, or the files / folders given; the next file plays by itself; F7 / F8, the Playlist panel |
| Resume where you left off | Suggested 2026-12-11 | ✅ 0.13: `~/.local/state/nitid/resume`; finished or barely-started files start at 0; Home goes back to the start |
| Choosing the sound track | Suggested 2026-12-11 | ✅ 0.13: A, the Audio menu, `--audio-track`; the language kept for the next file; recordings and exports copy it |
| Chapters | Suggested 2026-12-11 | ✅ 0.13: `;` / `'`, marks on the seek bar, the chapter list |
| Media keys through the desktop (MPRIS) | Suggested 2026-12-11 (rank 1) | ✅ 0.14: the media widget and lock screen, headphone buttons and media keys, `--no-mpris` |
| User guide | Suggested 2026-12-11 (rank 11) | ✅ 0.14: [docs/user-guide.md](docs/user-guide.md), linked from the README and in the tarball |

**Left out while building (smaller gaps)**

| Item | From | Why it was left out | Size |
|---|---|---|---|
| SMAA anti-aliasing | Phase 5 (0.8) | FXAA covered the need. SMAA is three passes plus two lookup tables from the reference code (MIT). Keeps text and fine detail sharper than FXAA. Goes in as `AntiAlias::Smaa` / `aa=smaa`. | ~1 day |
| Keys with modifiers (`Ctrl+K`, `Alt+…`, `Shift+…`) | Phase 5 (0.8) | No default key needed one. KeyMap matches plain keys only; needs parsing, modifier matching, and the F1 list / `--keys` output. | ~½ day |
| Recording a file across a seek | Phase 5 (0.8) | A seek ends the recording, because the copied sound must stay continuous. Would need sound re-encoding or a new segment per seek. | medium |
| Sound with screen capture | Phase 3 (0.4) | Live input is video only (no sound capture, so recordings of it have no sound). PipeWire can capture the desktop's sound. | medium |
| Frame generation HIGH misses some refreshes | Phase 2 (0.3) | 0–50 missed in 12 s at 165 Hz when a ~10 ms generation burst holds the GPU at the wrong moment; MEDIUM (the default) is clean. | investigation |
| The players' missing-runtime tooltips seen on screen | 0.12.2 | The text is tested (it is `nitid-cli info`'s, tests/v0.12/03) and both players build, but nobody has hovered over a greyed-out choice yet to check the wrapping and size. Start a player with `NITID_VFX_DIR` / `NITID_DLSS_DIR` pointing at an empty folder and hover over Upscaler, Enhance and Frame gen. | minutes |
| Virtual camera extras in the AUR packages | Arch package (0.12.1) | A `modules-load.d` / `modprobe.d` file so v4l2loopback loads at boot, and a polkit action + fixed helper in `/usr/lib/nitid/` so the prompt says "Nitid needs to load the virtual camera driver" instead of the raw `modprobe` line. Today the packages work like the tarball (pkexec, 0.10.2). | small |
| The desktop's media widget and lock screen seen on screen | 0.14 | The D-Bus side is tested (tests/v0.14/01) but nobody has looked at KDE's widget yet (no desktop screenshots). Play a video and open the media widget: it should show "Nitid" with its icon, the title and the position. Also press a keyboard media key while Nitid has the focus: it should pause once, not twice (Nitid maps those keys itself too). | minutes |
| The start-up message box seen on screen | 0.14.1 | Its text and line lengths are tested (tests/v0.14/03, through zenity's command line on a private virtual KWin), not its look. Run `env VK_ICD_FILENAMES=/nonexistent nitid` from KRunner (not a terminal): a "Nitid" box should say Vulkan isn't working and to restart after a driver update; OK closes it. The GPU failing while playing (same code path) can't be caused on purpose and is untested. | minutes |

**Suggested features not chosen yet** (suggested 2026-12-11 and ranked 2026-12-12 by how useful they are; the user
chose MPRIS and the user guide for 0.14)

| Rank | Item | What it does for the user | Size |
|---|---|---|---|
| 2 | Streaming links (yt-dlp) | Play a YouTube / website link with the enhancements; the low-quality video people watch most is online | small–medium |
| 3 | Seek-bar preview pictures | A small picture of that moment when hovering over the seek bar, to find a scene | medium |
| 4 | Screenshot | One key saves the enhanced picture as a PNG | small |
| 5 | Zoom, crop, aspect ratio | Fill the screen, cut burned-in black bars, force 4:3 / 16:9 for files stored at the wrong shape | small–medium |
| 6 | Automatic settings per video | Pick the upscaler, enhancement and frame generation from the video's resolution, quality and frame rate | small–medium |
| 7 | Deinterlacing | Old DVDs, TV and camcorder recordings without comb lines (the upscaler sharpens them today) | medium |
| 8 | Batch export | `nitid-cli export` on a whole folder | small–medium |
| 9 | Anime upscaler | A second upscaler for drawn video (crisp lines, flat colour), e.g. Anime4K (MIT) | medium |
| 10 | Frame by frame | Step one frame forward / back while paused | small |
| 12 | Lower-power mode | One switch for lighter settings and no frame generation (laptops, quiet PCs) | small |
| 13 | `nitid-cli report` | One file with the GPU, driver, version, runtimes and recent errors for bug reports | small |
| 14 | Update check | Tells tarball users about a new version (AUR users already get it) | small |
| 15 | `nitid-cli compare` | A side-by-side / split video of two settings, saved to a file | small |
| 16 | Interface translations | Menus and messages in other languages; ongoing work for every new feature | medium, then ongoing |
| 17 | A Nitid filter / plugin for mpv | Nitid's upscaling inside mpv; ties Nitid to mpv's internals | large |

**Waiting on hardware or a later decision**

| Item | From | Notes |
|---|---|---|
| HDR: TrueHDR + HDR10 output | Phase 0 / Phase 2 (0.3) | VFX TrueHDR runs (1.1 ms at 4K, spike V4) but HDR output (spikes M3, H1) and viewing were postponed. The biggest Veyra feature Nitid still lacks (the others: capture card, SMAA, gamepad). |
| Capture card input | Phase 0 / Phase 3 (0.4) | Spikes M6, S8 skipped: no capture card to test with. |
| Other distribution packages | 0.12.1 | Not asked for yet. Today: the AUR and the GitHub tarball (which runs on Ubuntu 24.04+, Debian 13+, Fedora 39+). Possible later: .deb, .rpm, AppImage, Flathub. |

**Waiting on the user**

| Item | Notes |
|---|---|
| G1–G5 (game results) | Spikes run by the user, results not reported yet ([tools/spikes/README.md](tools/spikes/README.md)). |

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

An engine plus apps that take **a video file, a capture card, or your screen**, and enhance it
live on an RTX GPU:

- AI upscaling (VFX SDK VSR, or DLSS on video the way Veyra does it)
- AI frame generation (VFX SDK, or DLSS Frame Gen up to 6x)
- SDR to HDR
- Shown fullscreen with low lag, and optionally recorded or sent to OBS or Discord

| Component | What it is |
|---|---|
| **libnitid** | The engine: inputs, GPU pipeline, NVIDIA AI effects, display, recording. No UI code. |
| **nitid** | The GUI player you run day to day (SDL3 window + ImGui overlay). |
| **nitid-qt** | The same player with a desktop-style Qt Quick interface (added in Phase 7, 0.10). |
| **nitid-cli** | No window: export files, benchmarks, virtual camera, automated tests. |

**Target:** Linux (Wayland first, KDE tested), NVIDIA RTX GPUs. Frame generation needs RTX 40 or 50.

## 2. Tech stack

What Nitid is actually built with (updated 2026-12-05; the first plan had HLSL shaders through DXC, volk / VMA,
toml++ / spdlog and an optical-flow shader fallback, none of which was needed).

| Layer | Choice | Used in | Why |
|---|---|---|---|
| Language | **C++23** | all | All NVIDIA SDKs, Vulkan and FFmpeg have C/C++ APIs, and Veyra is C++ too |
| Build | CMake + Ninja; **each component is its own CMake project** | all | Build together or separately (see section 6) |
| GPU | **Vulkan 1.3** (dynamic rendering) + **CUDA** (driver API), sharing memory and semaphores | libnitid | DLSS has Linux support only through Vulkan; the VFX SDK runs on CUDA |
| Image processing | **CUDA kernels** (colour conversion, FSR 1 / NIS ports, FXAA, colour, 3D LUT), compiled to PTX and embedded | libnitid | Frames already live in CUDA memory for the VFX SDK |
| Vulkan shaders | GLSL → SPIR-V with glslc, committed as `*.spv.inc` | libnitid (subtitles), DLSS 5 helper (layer mix) | Only two small shaders, so no shader compiler is needed to build |
| AI upscaling | **NVIDIA VFX SDK**: VideoSuperRes | libnitid | Built for video (the default upscaler) |
| AI frame gen (video) | **NVIDIA VFX SDK**: VideoFrameGeneration | libnitid | The same SDK Veyra uses for this (the default frame generator) |
| SDR to HDR | **NVIDIA VFX SDK**: TrueHDR | – | Postponed with HDR output (see To do later) |
| DLSS | **NVIDIA DLSS SDK 310.9.16**: `libnvidia-ngx-dlss.so`, `libnvidia-ngx-dlssg.so` | `libnitid-dlss.so` (separate module) | Veyra-style DLSS upscaling and Frame Gen on video |
| DLSS 5 | NVIDIA's Windows `nvngx_dlssnr.dll` (user-supplied) in a MinGW helper under Steam's Proton | `dlss5-helper/` | NVIDIA ships no Linux version yet (spikes S10–S12) |
| Motion estimation | **`VK_NV_optical_flow`** (hardware) | libnitid | Motion vectors for DLSS; every DLSS-capable GPU has the flow engine, so the shader fallback was dropped |
| Decoding | **FFmpeg** with NVDEC, colour conversion on the GPU | libnitid | Files of any common format |
| Screen capture | **xdg-desktop-portal + PipeWire** (DMA-BUF) | libnitid | The standard way to capture the screen on Wayland |
| Capture card | V4L2 | – | Not built: no card to test with |
| Audio | **PipeWire**; **SoundTouch** for playback speed (bundled) | libnitid | Sound kept in sync with the picture; pitch kept at other speeds |
| Subtitles | **libass**, FriBidi, HarfBuzz (bundled); fontconfig + FreeType (host) | libnitid | Every common text and picture subtitle format, drawn at the window's resolution |
| Recording / export | FFmpeg with **NVENC** (H.264, HEVC, AV1) | libnitid | Records the enhanced output |
| Virtual camera | **v4l2loopback** | libnitid | OBS, Discord and Zoom can use the enhanced feed |
| Presets / keys / logs | Own `key = value` files (presets, keys.conf, subtitles.conf); own small logger (`NITID_LOG`) | libnitid, apps/core | No extra libraries needed |
| Window and input | **SDL3** | nitid, apps/core | Wayland, Vulkan, fullscreen (gamepads: postponed) |
| UI | **Dear ImGui** drawn over the video (`nitid`); **Qt Quick 6** on Nitid's Vulkan device (`nitid-qt`, 0.10) | nitid, nitid-qt | A light overlay player and a desktop-style one, the same features |
| Command line | CLI11 | nitid-cli, apps/core | Subcommands and flags |
| License | **MIT** (decided 2026-12-01) | all | No Veyra code is reused; GPL would clash with the NVIDIA SDK code in the DLSS module |
| Packaging | GitHub release tarball (FFmpeg, SDL3, Qt and the rest bundled); Arch Linux: the AUR (`nitid-bin`, `nitid` split into `libnitid` / `nitid` / `nitid-qt` / `nitid-cli`) | all | NVIDIA's runtimes are never bundled: `nitid-vfx-runtime` / `nitid-dlss-runtime` or the `nitid-setup-*` scripts download them from NVIDIA |

## 3. How frames flow

```
 Input                Prepare              Enhance                     Output
┌────────────┐    ┌──────────────┐    ┌──────────────────────┐    ┌──────────────┐
│ File/FFmpeg│    │ YUV → RGB    │    │ Upscale (choose one):│    │ Vulkan window│
│ Capture    │──▶ │ linear color,│──▶ │  VFX VSR / DLSS SR / │──▶ │ even frame   │
│ PipeWire   │    │ (CUDA)       │    │  NIS / FSR1          │    │ timing,      │
└────────────┘    └──────┬───────┘    │ DLSS 5 (optional)    │    │ subtitles    │
                         │            │ Sharpen / LUT / color│    ├──────────────┤
                         ▼            │ Frame gen (choose):  │    │ NVENC record │
                  ┌──────────────┐    │  VFX VFG / DLSS-G    │    │ Virtual cam  │
                  │ Optical flow │──▶ │  (motion vectors +   │    └──────────────┘
                  │ NVOF         │    │   flat depth)        │
                  └──────────────┘    └──────────────────────┘
        ◀──────────────────────── all inside libnitid ────────────────────────▶

   nitid (GUI): changes settings, reads stats, draws the ImGui overlay through the
                engine's per-frame overlay hook
   nitid-qt:    the same through the shared app core; Qt owns the window, the engine draws into a texture
   nitid-cli:   same settings and stats, no window (export, benchmark, virtual cam)
```

As built, the first plan's "linear colour, HDR" preparation and TrueHDR / HDR output are not there (HDR is
postponed); the capture card input was skipped. Frames stay on the GPU the whole way. CUDA and Vulkan share memory, so nothing is copied through the CPU.

## 4. Features compared with Veyra

✅ done, ⏳ not done (see To do later), ➖ left out.

| Veyra (Windows) | Nitid (Linux) | Component | Phase / version |
|---|---|---|---|
| Video file playback with audio | ✅ FFmpeg (NVDEC) + PipeWire, sound kept in sync | libnitid, players | 1 / 0.2 |
| Capture card | ⏳ V4L2: skipped, no card to test with | libnitid | 3 |
| Screen capture / game mode | ✅ PipeWire portal, low-latency and smooth live modes | libnitid | 3 / 0.4 |
| Driver RTX VSR | ✅ replaced by **VFX SDK VSR** (the default upscaler), with denoise and deblur clean-up modes | libnitid | 2 / 0.1, 0.3 |
| RTX Video HDR | ⏳ **VFX SDK TrueHDR**: runs (spike V4), postponed with HDR output | libnitid | 2 |
| Video frame generation (VFX SDK) | ✅ Same SDK, up to one new frame per display refresh (24 fps → 165 Hz) | libnitid | 2 / 0.1, 0.3 |
| DLSS upscaling on video | ✅ Optical flow + flat depth + DLSS SR (presets, DLAA, up to 3x) | libnitid | 4 / 0.5 |
| DLSS Frame Gen on video | ✅ DLSS-G full / lite, 2x–6x | libnitid | 4 / 0.5 |
| DLSS 5 neural rendering, stacked layers | ✅ up to 4 layers, through Proton (user-supplied DLL) | libnitid, `dlss5-helper/` | 0.6, 0.7 |
| FSR / NIS spatial upscaling | ✅ CUDA ports of the MIT shaders | libnitid | 1 / 0.2 |
| Sharpening, FXAA, 3D LUT, color controls | ✅ CUDA kernels (RCAS sharpening, FXAA, colour, .cube LUTs) | libnitid | 5 / 0.8 |
| SMAA | ⏳ FXAA covers it for now | libnitid | 5 |
| Side-by-side original vs. enhanced | ✅ draggable split line | libnitid, players | 2 / 0.3 |
| Per-stage timing and stats overlay | ✅ per-stage times (decode, upload, upscale, frame gen, optical flow, DLSS 5), missed refreshes, display latency | libnitid (stats), players (overlay) | 1–2 |
| Recording and export | ✅ NVENC (HEVC, H.264, AV1): player recording (F9), `nitid-cli export` | libnitid, players, nitid-cli | 5 / 0.8 |
| Virtual camera | ✅ v4l2loopback, sets itself up through the desktop's password prompt (0.10.2) | libnitid, players, nitid-cli | 5 / 0.8 |
| Presets, hotkeys | ✅ presets, keys.conf | libnitid (presets), apps/core (keys) | 5 / 0.8 |
| Gamepad control | ⏳ postponed by the user | apps/core | 5 |
| — (new in Nitid) | ✅ Headless benchmarks and automated quality tests | nitid-cli | 1–2 |
| — (new in Nitid) | ✅ A second, Qt Quick player (`nitid-qt`) with the same features | nitid-qt | 7 / 0.10 |
| — (new in Nitid) | ✅ Subtitles (the video's tracks and files, libass), playback speed 0.25x–4x | libnitid, players | 0.11, 0.12 |
| — (new in Nitid) | ✅ Arch Linux packages on the AUR | packaging | 0.12.1 |
| Moonlight / PS5 / Xbox streaming | ⏳ Later: moonlight-common-c, chiaki-ng | libnitid | 6 |
| Real-time subtitle translation | ⏳ Later: whisper.cpp | libnitid | 6 |
| **Not included** | ➖ Driver RTX VSR (not on Linux), AMD/Intel AI backends, RTX 30 Frame Gen unlock patches, Windows-specific features | – | – |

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
  `nitid`, its own tests, and Qt bundled in the Linux tarball (built: Qt 6.7+ is needed, 6.12.1 is bundled; Ubuntu 24.04 has only Qt 6.4).

**Rough time:** Phases 0–3 give a useful app in about 4–6 weeks. Phase 4 adds another 2–4 weeks,
because frame timing and artifact fixes take time. These are estimates.

## 6. Code layout

One repo: the engine and three apps. Each is its own CMake project, so it can be built on its own and shipped as a
separate package (the AUR's `nitid` does: `libnitid` / `nitid` / `nitid-qt` / `nitid-cli`). The release tarball
and `nitid-bin` ship them together.

As built in 0.12 (each folder in detail: [docs/architecture.md](docs/architecture.md)):

```
nitid/
  CMakeLists.txt          combined build (engine + all apps)
  libnitid/               engine library → libnitid.so + CMake package "libnitid"
    include/nitid/        public API (the only thing apps may include)
    src/
      engine.cpp   Engine implementation (drives one frame per call); settings.cpp, presets.cpp
      core/        log, queue, timing helpers, .cube LUTs, runtime_search (where NVIDIA's runtimes are looked for)
      gpu/         Vulkan device, CUDA context, Vulkan↔CUDA sharing, CUDA kernels (kernels/*.cu), FSR 1 / NIS,
                   picture adjustments, optical flow
      audio/       sound player (PipeWire), A/V sync, playback speed (SoundTouch)
      platform/    PipeWire and D-Bus loaded at run time
      input/       FrameSource: FFmpeg file, PipeWire screen capture + portal; scene cuts
      vfx/         VFX runtime loader, VSR, frame generation
      dlss/        finds and loads libnitid-dlss.so and NVIDIA's DLSS runtime; DLSS SR, DLSS-G
      dlss5/       finds the helper, the DLL and Steam's Protons; talks to the helper
      subtitles/   tracks and files through FFmpeg, libass rendering
      pipeline/    upscale → DLSS 5 → frame gen chain, render-ahead worker, display clock, size maths
      output/      swapchain and texture presenters, NVENC recorder, virtual camera, subtitle layer
    dlss-module/   libnitid-dlss.so: all DLSS SDK (NGX) code, kept out of libnitid
    dlss5-helper/  nitid-dlss5-helper.exe (MinGW) that runs NVIDIA's DLSS 5 DLL under Proton
    tests/         unit tests (ctest)
    cmake/         package config template, PTX embedding
  apps/
    core/                 shared player logic (Player, options, keys, camera setup, subtitles choice, stats text)
    common/               settings command-line options shared by all apps
    nitid/src/            GUI player: SDL3 window + Dear ImGui (ui/)
    nitid-qt/             GUI player: Qt Quick (qml/) + C++ bridge
    nitid-cli/src/        headless: commands/ (info, bench, export, camera, presets, ...)
  tests/v0.1 .. v0.12/    feature tests per version (run.sh + NOTES.md + dated output per test)
  tests/release/          release tarball tests on a GPU machine
  packaging/linux/        release tarball build (Docker / CI), nitid-setup-vfx / -dlss / -dlss5, pinned versions
  packaging/arch/         Arch build from source (CI); aur/: the AUR packages, their test and publish scripts
  packaging/desktop/      app menu entries and icons
  scripts/                bump-version, check-version, release-notes, media and SDK fetching, quality scores
  .github/workflows/      ci.yml, release.yml, build-linux.yml, build-arch.yml, aur.yml
  CHANGELOG.md            per-version changes (top of each GitHub release)
  docs/                   architecture, building, releasing
  tools/spikes/           Phase 0 feasibility programs (and Q1, the Qt spike)
```

**Rules**

- `libnitid` has **no UI dependencies** (no SDL, no ImGui, no Qt). It exposes settings, stats and a
  per-frame overlay hook. Apps change settings and read stats; the engine never includes app code.
- Apps include **only** `libnitid/include/nitid/` and link the `nitid::nitid` target.
- `libnitid` is a shared library with hidden symbol visibility: only `NITID_EXPORT` symbols are
  public, so the API boundary is explicit and safe to package separately.
- While on 0.x, a minor version bump may break the API (`SameMinorVersion` compatibility).

**Building**

```sh
# Everything together (normal development)
cmake -S . -B build -G Ninja && cmake --build build
#   options: -DNITID_BUILD_GUI=OFF  -DNITID_BUILD_QT=OFF  -DNITID_BUILD_CLI=OFF  -DNITID_BUILD_TESTS=OFF

# Each component separately
cmake -S libnitid -B build-lib -G Ninja -DCMAKE_INSTALL_PREFIX=$PREFIX
cmake --build build-lib && cmake --install build-lib

cmake -S apps/nitid -B build-gui -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX
cmake --build build-gui

cmake -S apps/nitid-qt -B build-qt -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX
cmake --build build-qt

cmake -S apps/nitid-cli -B build-cli -G Ninja -DCMAKE_PREFIX_PATH=$PREFIX
cmake --build build-cli
```

In the combined build the apps link the in-tree engine target directly; standalone, they find
the installed engine with `find_package(libnitid)`. Installed binaries locate `libnitid.so`
via `RUNPATH $ORIGIN/../lib`.

**Packaging:** the tarball and `nitid-bin` install everything together; the AUR's `nitid` is built once and split
into `libnitid`, `nitid`, `nitid-qt` and `nitid-cli` (0.12.1) without moving code. If a component needs its own
repo, `git subtree split --prefix=libnitid` extracts it with history.

## 7. Risks

| Risk | Impact | Fallback | What happened |
|---|---|---|---|
| DLSS-G doesn't work outside a game's swapchain on Vulkan | No DLSS Frame Gen | VFX frame generation | ✅ Works in Nitid's own pipeline (spike S3, 0.5) |
| VFX SDK on Linux is labelled Early Access (according to vsr-player) and could change | Builds break on updates | Pin a version and check it on startup | Pinned (`packaging/linux/versions.env`, `nitid-vfx-runtime`) |
| HDR on NVIDIA + KDE Wayland is still new | No HDR output | SDR output with tone mapping | ⏳ HDR postponed; SDR only |
| DLSS on video shows artifacts | Worse picture | Use VFX VSR by default and keep DLSS marked experimental | VSR is the default; DLSS stays below VSR on compressed video (0.5) |
| Frame generation adds lag | Bad for fast games | Low-latency mode, with frame generation off for competitive play | ✅ Low-latency and smooth live modes (0.4) |
| NVIDIA SDK licenses | Limits on sharing the files | Don't bundle the SDKs; download them during install | ✅ Never bundled: setup scripts and the AUR runtime packages download them from NVIDIA; the DLSS 5 DLL is the user's own |
| Engine API changes often while features are added | Apps break between versions | Keep all apps in this repo and ship them together until 1.0 | Kept: one repo, one version for everything |

## 8. Decisions

**Made**

- Name: **Nitid** (see README).
- Layout: one repo, the engine and three apps (libnitid, nitid, nitid-qt, nitid-cli), each buildable on its own.
- License: MIT (2026-12-01).
- Distribution: GitHub release tarball and the AUR (0.12.1). NVIDIA's runtimes are AUR dependencies of Nitid
  (0.12.2), never bundled.

**Open**

1. ~~**License:**~~ decided: MIT (2026-12-01).
2. ~~**Main use:**~~ in practice video files came first (0.1–0.3), then screen capture (0.4); the capture card
   waits for a card.
3. **Capture card model**, if any, so we can test with its formats.

## References

- Veyra (reference design, GPL-3.0): https://github.com/Likely7/Veyra-NRVideo
- NVIDIA DLSS SDK (includes Linux x86_64 libraries): https://github.com/NVIDIA/DLSS
- NVIDIA VFX SDK, Video Super Resolution: https://docs.nvidia.com/maxine/vfx/latest/Filters/VideoSuperResolution.html
- NVIDIA DLSS / Smooth Motion / Reflex on Linux: https://docs.nvidia.com/datacenter/tesla/driver-installation-guide/latest/gaming.html
- vsr-player (VFX SDK on Linux, prior art): https://github.com/zhangmq/vsr-player
