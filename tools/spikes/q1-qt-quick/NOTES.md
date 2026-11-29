# Q1: Does Qt Quick work as Nitid's interface?

- **Result:** ✅ **Qt Quick can be Nitid's interface without losing anything: the same picture, the same pacing.**
  - **Same picture:** the video Qt shows is bit for bit `nitid`'s window image (letterboxed video, compare view).
  - **Same pacing:** 165 fps at 165 Hz with frame generation at the refresh and without it, on both of Qt's render
    loops. Misses come in rare bursts on this desktop, for `nitid` too (16 runs per app: Qt threaded loop 2 in
    total, basic loop 20, `nitid` 30).
  - **Resizing** while playing (the image is replaced while Qt uses it): no errors, no misses.
  - **Live input** (PipeWire) works the same: 60 fps in, 165 fps out.
  - **Recommendation for `nitid-qt`:** Qt's threaded render loop (Qt's default on Linux; the interface thread stays
    free), all engine calls on Qt's render thread.
- **Date:** 2026-11-29
- **Versions:** Qt 6.12.0 (Arch), driver 620.73.04, RTX 5080, KDE Plasma (Wayland), 165 Hz display
- **How to run:** `tools/spikes/q1-qt-quick/run.sh` (installs libnitid from `./build` into `/tmp/nitid-prefix` and
  builds the spike against it). Opens windows; don't type while it runs.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## How it works

```
 engine (libnitid)                                  Qt Quick (render thread)
 ─────────────────                                  ────────────────────────
 creates VkInstance + VkDevice  ───── adopted ────▶ QVulkanInstance::setVkInstance,
 (CUDA interop, DLSS, capture,                      QQuickGraphicsDevice::fromDeviceObjects
  + the app's surface / swapchain extensions)        (queue 0 of the family = the engine's render queue)
                                                    sync:   VideoItem::updatePaintNode
 texture_image(): one RGBA8 image ◀─── resize ────          (wraps the image once: QSGVulkanTexture::fromNative)
                                                    beforeRendering:
 render_texture_frame(cmd) ◀── Qt's command buffer ─        player.before_render / render / after_render
   CUDA copy (finished on the CPU), then the same           (QSGRendererInterface::CommandListResource)
   blit as the swapchain presenter, into the image  render pass: the image as a texture + the QML bar on top
                                                    Qt presents (FIFO)
```

- **Engine: texture output** ([texture_presenter.cpp](../../../libnitid/src/output/texture_presenter.cpp),
  `Engine::attach_texture_output` / `texture_image` / `render_texture_frame`):
  - The engine draws the same window picture the swapchain presenter draws (black, letterboxed video, compare split;
    the blit is now shared: [video_blit.cpp](../../../libnitid/src/output/video_blit.cpp)), into one image the app
    samples. Its commands go into the app's command buffer, so they run on Qt's frame, in order, on one queue.
  - **No semaphores needed:** CUDA's copy into the upload buffer is finished on the CPU before the commands are
    recorded (the same `cuStreamSynchronize` the swapchain presenter already does). The upload buffers rotate over
    4 frames (Qt has at most 2 in flight). The image is written and sampled on one queue, ordered by barriers.
  - **The image only changes on resize** (`resize_window`, called from the item's sync step while the GUI thread
    waits), so Qt wraps it once per size.
  - **Device:** created without a surface but with `VK_KHR_swapchain` for the app.
  - **Timing:** without the swapchain the engine can't see when frames reach the screen; it counts gaps of more
    than 1.5 refreshes between its frames (Qt blocks on FIFO before each). The A/V-sync delay is an estimate,
    3 refreshes (the app can pass a better one: `TextureTarget::display_latency_s`).
  - **Test hook:** `--capture-at` saves the picture (not Qt's controls), read back a few frames later.
- **The spike** ([main.cpp](main.cpp), [video_item.cpp](video_item.cpp), [main.qml](main.qml)): the shared player
  logic (`apps/core`), so it takes `nitid`'s options and prints `nitid`'s report; a `VideoView` item; a QML bar with
  an animated seek handle and an fps text, drawn over the video every frame. All engine calls after start-up are
  on Qt's render thread.

## Results

| Check | Result |
|---|---|
| Picture vs `nitid` (VSR, letterboxed, 1280x720) | identical, bit for bit |
| Compare view vs `nitid` (FSR, split 0.3) | identical, bit for bit |
| Pacing, frame gen at the refresh / off, 4 runs each per app (two full runs) | 164.8–165.4 fps everywhere; misses: Qt threaded 2, Qt basic 20, `nitid` 30 (single bursts) |
| Output frames in 12 s (expected 165 × 12 = 1980) | 1966–1981 for every app |
| Resize ×3 while playing, validation on | exit 0, no Nitid validation messages, 0 misses |
| Live input, test pattern 60 fps | 60.0 fps in, 1639–1640 frames out, 0–1 misses for both |

![Nitid's window drawn by Qt Quick, with the QML bar](window-qt-quick.jpg)

The window above is Qt's `grabWindow` of Nitid's own window (not a desktop screenshot).

## Findings

- **Qt adopts Nitid's instance and device without changes to Qt.** Qt needs its surface extensions on the
  instance: the app asks a throwaway `QVulkanInstance` for them and passes them in
  `EngineOptions::instance_extensions`.
- **Also pass Qt's preferred instance extensions** (`VK_EXT_swapchain_colorspace`). On Wayland, Qt deliberately
  picks the pass-through colour space (Qt does the colour management itself, and stops the driver from doing it
  a second time); without the extension that is a validation error. (= `QRhiVulkanInitParams::preferredInstanceExtensions()`,
  written out so the app needs no private Qt headers.)
- **Qt 6.12.0 has its own validation messages:** `VUID-VkImageCreateInfo-initialLayout-12478` (Qt creates
  textures as PREINITIALIZED with optimal tiling). Qt's current source fixes it ("Must be UNDEFINED (and not
  PREINITIALIZED) with optimal tiling"). Harmless on NVIDIA; not Nitid's.
- **Live input delay can't be compared yet.** `nitid` measures when frames reach the screen; the spike adds an
  estimate (3 refreshes). Measured parts: `nitid` 15.4 / 29.5 ms in two runs, the spike 26.8 / 26.1 ms. For
  `nitid-qt`, a better estimate (or a measurement through Wayland's presentation feedback) is an open item.
- **My mistakes on the way:** the first measuring run had a QML bug (the animation's end was read while the bar
  was still 0 wide, so the handle hardly moved); the pacing was measured again with the fixed animation, and the
  first run's numbers agree (misses: Qt threaded 2 in 4 runs, basic 0, `nitid` 0).

## What this means for 0.10

- `nitid-qt` = this spike grown into an app: the QML interface (controls, settings, stats, keys, file dialog,
  notices) on the shared `Player`, with Qt's threaded render loop.
- Engine calls from the interface (buttons, settings) must reach the render thread: queue them and apply them in
  the sync step (the GUI thread waits there), as the spike does with the size.
