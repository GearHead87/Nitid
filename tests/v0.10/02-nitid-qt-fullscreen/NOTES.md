# 0.10 step 2: nitid-qt froze after a fullscreen switch; controls lagged behind the mouse

- **Result:** ✅ **Fixed: 0 of 30 fullscreen runs froze (0.10.0: 8 of 8 without validation).**
  - **0.10.0 tarball:** froze in 4 of 4 runs with upscaling and frame generation off, and in 4 of 4 with the default
    settings. Every frozen run had a GPU fault (NVIDIA Xid 13, a shader MMU fault in nitid-qt) and Qt reported a
    lost device. With Vulkan validation on: 0 of 4 (see below why).
  - **Fixed build** (release tarball built with the fix, Qt 6.12.1): 0 of 10 froze in each case (off / defaults /
    validation), no GPU faults, no Nitid validation messages, all 6 keys acted every time.
- **Date:** 2026-11-30
- **How to run:** `tests/v0.10/02-nitid-qt-fullscreen/run.sh [nitid-qt binary] [runs]` (opens windows; don't type)
- **Full output:** [output-2026-11-30-v0.10.1.md](output-2026-11-30-v0.10.1.md) (the 0.10.1 tarball: 0 of 15 froze),
  [output-2026-11-30-fixed.md](output-2026-11-30-fixed.md),
  [output-2026-11-30-v0.10.0.md](output-2026-11-30-v0.10.0.md) (the published tarball)

## The freeze

Found while checking the controls fix below: the v0.10/01 fullscreen section (H) timed out, and so did the released
code (3 of 5 runs).

- **What happened:** all threads idle, no deadlock. Qt's log: "Device loss detected in vkWaitForFences()"; the kernel
  log: Xid 13, "Graphics SM Warp Exception ... MMU Fault" in nitid-qt. After a lost device Qt drops its scene graph
  and draws nothing more, so the picture froze and `--quit-after` never came.
- **Cause:** a resize gives the engine's texture output a new image (the old one is destroyed). `VideoView` wrapped
  a new image for Qt only when the `VkImage` handle changed, and the NVIDIA driver often hands the new image the old
  one's handle (it reuses the freed memory). Qt kept its view of the destroyed image and sampled freed memory.
- **Narrowed down:** with upscaling and frame generation off it froze 8 of 8 (nothing else is allocated in between,
  so the handle is reused every time); with the texture never resized, 0 of 6.
- **Fix:** `VideoView` also re-wraps when the size changes (the image is recreated exactly then).
- **Why the 0.10 tests missed it:** v0.10/01 runs fullscreen with `--validation`. The validation layer gives every
  object a handle of its own, so a new image never had the old one's: it passed there by luck.

## Not ours: Qt 6.12.0's "swapchain out of date" loop

Builds against Qt **6.12.0** (Arch's package today) can still freeze in fullscreen, without a GPU fault: when the
window loses focus while fullscreen, the swapchain reports "out of date" with the size unchanged, and Qt 6.12.0
retries forever without rebuilding it (log: "bailing out due to failed beginFrame", then nothing). Qt 6.12.1 rebuilds
the swapchain then (`swapchainOutOfDate` in qsgthreadedrenderloop.cpp, absent in 6.12.0). The release tarball bundles
6.12.1. This is why v0.10/01 section H can still time out with the dev build on Arch.

## The controls lagged (the user's report)

"nitid-qt is laggy when I change settings quickly and enable compare". Measured first (a temporary probe, not
committed): 165 fps throughout, QML updates about 1 ms of GUI-thread time 30 times a second, the render thread
0.2 ms per frame, even with 1000 setting changes a second and compare on. So nothing was overloaded. The lag was in
how values came back: every control showed the engine's last snapshot, which reached the QML at most 30 times a
second and a few frames old.

- A slider being dragged was set back to an older value by each late snapshot (the handle jumped back, then forward).
- With compare on, the line and its labels followed the snapshot (30 Hz, late) while the picture's split moved at once.

**Fix (bridge):** the GUI thread keeps its own copy of what the user edits (settings, DLSS 5 layers, compare line,
volume, mute, sound offset). An edit shows at once (in the same frame the engine gets it) and snapshots taken before
the render thread has run every queued command no longer overwrite it; changes from elsewhere (keys, presets) still
come in from the snapshot. The settings properties are rebuilt only when a setting changed (they used to be rebuilt
with the playback state 30 times a second), a burst of slider moves is applied to the engine once per frame, and the
window title is set only when it changes.

Checked with v0.10/01 (dev build, 2026-11-30): text, pictures (bit for bit, compare view included), the 106-line
scripted run (19 of 19 keys), the interface images, DLSS 5 two layers (9.37 ms vs nitid 9.32), recording, live input
and pacing all as before; section H timed out once (the Qt 6.12.0 loop above, no GPU fault).
