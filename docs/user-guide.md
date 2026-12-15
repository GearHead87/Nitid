# Nitid user guide

What each setting does, when to use it, and what to do when something isn't right. Installing, the keys and the
command line are in the [README](../README.md); `nitid --help` lists every option.

Nitid works in three steps, each frame: it **upscales** the video to your window, then **enhances** the picture
(optional), then **generates** extra frames in between so motion is smoother. Every step can be off. All settings
are in the Settings panel (`P`) and the most used ones have keys.

## Quick start: good settings for common videos

| Video | Upscaling | Frame generation | Why |
|---|---|---|---|
| Old or low-quality (480p, 720p, YouTube rips) | VSR **High** or **Ultra** | VFX Medium | VSR removes blocks and blur while it upscales |
| A good 1080p film on a 1440p or 4K screen | VSR **High**, or DLSS | VFX Medium | Sharp at full screen size; 24 fps made smooth |
| A 4K video on a 4K screen | Nothing to upscale: try Clean-up **Deblur** or **Denoise** if it's soft or noisy | VFX Medium | Upscaling only runs when the window is bigger than the video |
| Anime and cartoons | VSR **High**, or FSR 1 with a little sharpening: compare both (`X`) | VFX Medium (or off) | The AI upscalers are trained on filmed video; on drawn video the simpler FSR 1 can look as good |
| Sports, games, 60 fps video | VSR High | Off, or VFX Medium on a 120 Hz+ screen | 60 fps is already smooth; extra frames help only on fast screens |
| A game or stream (screen capture, `W`) | VSR or DLSS | Live mode **Smooth** if you want extra frames | Low latency (the default) shows the newest frame as soon as it arrives |

Settings you like can be saved as a **preset** (Settings panel → Presets, or `nitid-cli presets save NAME`); `K`
switches between them and `nitid --preset NAME` starts with one.

## Upscaling (`V` changes it, `B` the VSR quality)

Upscaling runs only when the window is larger than the video. In a window the video's own size or smaller there's
nothing to upscale, and [Clean-up](#clean-up-video-at-its-own-size) is used instead.

| Upscaler | What it is | Use it for |
|---|---|---|
| **VSR** (NVIDIA AI, the default) | AI super resolution; also removes compression blocks, banding and blur | Almost everything. Levels: Bicubic (plain scaling), Low, Medium, **High** (default), Ultra |
| **DLSS** (NVIDIA AI) | AI upscaling that uses several frames; up to 3x. At the video's own size it cleans up edges (DLAA) | Clean sources; a different look from VSR, so compare both (`X`) on your video. Model: Auto picks the one that did best in Nitid's tests |
| **FSR 1** (AMD) | Fast edge-aware upscaling with sharpening, no AI | Older or busier GPUs, anime; the Sharpness slider sets how crisp it is |
| **NIS** (NVIDIA) | Fast upscaling with sharpening, no AI; up to 2x | Like FSR 1 |
| **Off** | Plain scaling | Comparing, or saving GPU power |

Higher VSR levels cost more GPU time. If playback stutters (see [stats](#is-my-gpu-keeping-up)), go one level down.

## Clean-up (video at its own size)

When there's nothing to upscale, VSR's clean-up models can still help:

- **Denoise:** removes grain, noise and compression blocks.
- **Deblur:** sharpens a soft picture.

Strength Low to Ultra. Off by default, because a good video doesn't need it.

## Frame generation (`G` on / off)

Makes new frames between the video's real ones, so a 24 or 30 fps video moves as smoothly as your screen can show
(60, 120, 144, 165 Hz ...). Needs an RTX 40 or 50.

| Choice | What it does |
|---|---|
| **VFX** (default) | NVIDIA's video frame generation: a new frame for every refresh of your screen. Quality **Medium** is the default and the best balance; Low is lighter; High is the most detailed but can miss a refresh now and then |
| **DLSS** (`D` switches) | DLSS frame generation: 2x on an RTX 40, up to 6x on an RTX 50, chosen with `2` `3` `4` `6` (`0`: the step closest to your screen). **Lite** is much lighter on the GPU |
| **Off** | The video's own frames only |

- **Scene-cut detection** (on by default): at a cut to a new shot, the old shot is held instead of blending two
  unrelated pictures. Leave it on.
- Some people prefer films at their own 24 fps ("soap opera effect"): `G` turns it off.

## Enhance: DLSS 5 (`E`)

NVIDIA's neural rendering re-draws lighting, skin and materials. Optional and experimental: it needs Steam's Proton
and a copy of `nvngx_dlssnr.dll` you supply yourself (`nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll`). Styles
Default, Natural and Cinematic, with an intensity; up to 4 layers can run one after another. **Where** sets whether
it runs before or after upscaling: before is much cheaper, after adds more fine detail (Auto chooses).

## Picture

Applied after upscaling, before frame generation. Everything is off by default.

- **Anti-aliasing (FXAA):** smooths jagged edges (useful on games and old animation).
- **Sharpen:** extra crispness; a little goes a long way.
- **Brightness, contrast, saturation, gamma, temperature:** for dark, washed-out or too-blue videos.
- **LUT:** a `.cube` colour grade file, with a strength.

"Reset picture" puts them all back.

## Compare (`X`)

The original on the left and Nitid's picture on the right; drag the line. The best way to see what a setting does
on your video.

## Desktop media controls

Nitid shows up in your desktop's media controls (on KDE Plasma: the media player widget in the panel, the lock
screen; on GNOME: the notification area): play / pause, previous / next file, the position and the title. Headphone
buttons and the keyboard's media keys go through them too, so they work even when another window has the focus.
`--no-mpris` turns this off.

## Is my GPU keeping up?

Press `I` for the stats. The important number is **missed refreshes**: how often the screen had to show the same
picture twice because a frame wasn't ready. A few when a video starts or after a seek are normal (the AI models
load). If it keeps counting up while playing:

1. Frame generation quality one step down (VFX Medium or Low), or DLSS frame generation **Lite**.
2. VSR quality one step down.
3. Close other GPU-heavy programs (games, other players).
4. DLSS 5: fewer layers, or **Before upscaling**.

The window title also shows what runs right now.

## Something isn't right

| Problem | What to do |
|---|---|
| A choice is greyed out | Hover over it: it says what's missing. Usually an NVIDIA runtime: `nitid-cli info` shows where Nitid looked and how to install it |
| Nitid doesn't open: a message box says why | Usually the NVIDIA driver: after a driver update, restart the computer; otherwise install NVIDIA's driver (on Arch: `nvidia-utils`). The message box shows when Nitid is started from the app menu or a file manager; from a terminal the same text is printed there |
| Sound and picture out of step | `,` / `.` move the sound 10 ms earlier / later (`--audio-delay` from the start) |
| Subtitles too early or late | `-` / `=` move them 100 ms; size, colours and position in the Subtitles panel (`T`) |
| The video starts in the middle | It continues where you left it: `Home` goes back to the start; `--no-resume` turns this off |
| The next video starts by itself | The folder is a playlist: `--no-next` stops at the end of each file, `--no-folder` plays only the one file |
| Video looks too smooth (like TV) | Frame generation is on: `G` turns it off |
| Anything else | Run Nitid from a terminal to see its messages, and `nitid-cli info`; include both when you report a problem |
