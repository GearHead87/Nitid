# 0.14 step 2: playing on while the window is minimized

- **Result:** ✅ **Both players play on while minimized: the position goes on, the sound is heard before, during
  and after, and A/V is in sync afterwards (one resync, the one at the start).** 0.13.0's nitid-qt fails the same
  test (position stuck, silent after the window comes back, 236 resyncs); found by step 1.
- **Date:** 2026-12-12 (dev build 0.14.0; RTX 5080, driver 620.85.02, KDE Plasma Wayland, 165 Hz)
- **How to run:** `tests/v0.14/02-minimized/run.sh [bin dir]` (windows open; don't type; KWin's scripting minimizes
  and restores only the test's own window; sound to a null sink).
- **Full output:** [output-2026-12-12.md](output-2026-12-12.md); the same test on 0.13.0:
  [output-2026-12-12-v0.13.0.md](output-2026-12-12-v0.13.0.md)

## What was wrong

nitid-qt renders each frame from Qt's render thread (`QQuickWindow::beforeRendering`). Qt stops rendering a window
that isn't shown, so nothing called the engine: the playback clock stopped, the sound (a PipeWire stream) went on,
and after the window came back the A/V sync kept resyncing the sound to a picture that was seconds behind, and it
stayed silent. nitid (SDL) presents with Vulkan FIFO itself and keeps running when minimized.

## The fix

`Bridge::start_hidden_renderer` (`apps/nitid-qt/src/bridge.*`): a thread that, when Qt hasn't drawn for 200 ms,
renders the frames itself at the display's rate, into the same picture Qt shows (its own command buffer, submitted on
the engine's queue, waited for). A mutex makes Qt's render thread and this thread take turns; the time Qt last drew
is taken at the start and at the end of its frame and checked with the mutex held, so a slow Qt frame (loading AI
models) is never mistaken for a hidden window. When Qt draws again it takes over at its next frame. The terminal
says "Window not drawn (minimized or hidden): playing on" / "Window drawn again".

## Results

| | nitid | nitid-qt | nitid-qt 0.13.0 |
|---|---|---|---|
| Position while minimized ~6 s | 5.0 → 11.1 s ✅ | 5.0 → 11.0 s ✅ | 5.0 → 5.0 s ❌ |
| Sound before / minimized / after | 440 / 440 / 440 Hz ✅ | 440 / 440 / 440 Hz ✅ | 440 / 440 / silence ❌ |
| A/V at the end | −7.7 ms ✅ | +0.2 ms ✅ | +0.8 ms |
| Resyncs | 1 ✅ | 1 ✅ | 236 ❌ |
| A start loading the AI models: hidden-window messages | 0 ✅ | 0 ✅ | – |

- The handover costs nitid-qt 2 missed refreshes (the 200 ms before the thread takes over; seen in a separate
  run's stats).

## Not tested

- Another virtual desktop and the locked screen: Qt stops drawing for the same reason as when minimized, and the
  same thread takes over.
