# 0.8 step 6: Virtual camera (v4l2loopback)

- **Result:** ✅ **Nitid's picture works as a webcam.**
  - **Format:** YUYV at a fixed size (1920x1080 by default), the picture scaled to fit with black bars.
  - **Sources:** `nitid --camera` (or F10, or "Virtual camera" in the settings panel) sends what the player shows, screen capture included.
    `nitid-cli camera <file>` plays a file through Nitid in real time into it.
  - **What an app gets** (FFmpeg reading `/dev/video42` here): exactly 60 fps from the player, 24 fps from a 24 fps file, and the source's picture
    (53–62 dB).
  - **Pausing:** the camera keeps sending while paused.
  - **Cost:** no missed refreshes.
- **Date:** 2026-11-29
- **Setup (once per boot, needs root):**
  `sudo modprobe v4l2loopback devices=1 video_nr=42 card_label="Nitid Camera" exclusive_caps=1`.
  The user gave the sudo password for this test through a secure prompt (open item M5, done). The password file was deleted after the one command.
- **How to run:** `tests/v0.8/06-camera/run.sh` ([match.py](match.py) finds the source frame a camera frame shows). Files and a synthetic PipeWire
  test pattern only: nothing from the desktop.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **`output::V4l2Camera`** ([v4l2_camera.cpp](../../../libnitid/src/output/v4l2_camera.cpp)):
  - **Device:** finds the first v4l2loopback device (or takes `--device`) and sets YUYV, BT.601 limited, the usual webcam format.
  - **Conversion:** converts on its own CUDA stream (a new `rgba_to_yuyv` kernel that also scales to fit), then writes each frame to the device.
  - **Rate:** at most `max_fps` (60) on a fixed schedule.
  - **Errors:** say how to load v4l2loopback.
- **Engine:** `start_camera(CameraOptions)` / `stop_camera()` / `camera_active()`. It sends every frame shown (window output, timed by the
  wall clock, so a paused or ended video keeps the camera going) or produced (headless). `Stats` gained `camera_*`.
- **Player:** `--camera [DEVICE]`, `--camera-size`, the `camera` action (F10), and an "Output" section in the settings panel (Record / Stop recording,
  Virtual camera / Camera off, with their status).
- **`nitid-cli camera <file>`:** real-time pacing, loops by default (`--once`), `--seconds`, `--camera-size`, `--max-fps`, all settings options.

## Results

| Check | Result |
|---|---|
| A. `nitid-cli camera` sintel 1080p, 9 s | 216 frames sent, 0 late; the app read 1920x1080 YUYV at 23.9 fps; frames match sintel frames 86 and 126 at 53.4 / 62.0 dB |
| B. square camera 1080x1080 | picture centred, exact-black bars 310 / 310 rows ([camera-square.png](camera-square.png); sintel is itself letterboxed 1920x818, which fits as 460 rows) |
| C. player, VFX frame gen at 165 Hz, camera on (two runs) | 0 missed refreshes (off: 0, 0); the app read 360 frames in 6 s = 60.0 fps |
| C. paused 3 s while sending | largest gap 17 ms: frames keep coming |
| D. live input (1280x720 60 fps test pattern) | the app read 1920x1080 at 60.0 fps ([camera-live.png](camera-live.png)) |
| E. `--device /dev/null`, `/dev/video99` | "not a v4l2loopback device" / "can't open ...", each with the modprobe line |

- **Bug found and fixed.** The first version skipped frames closer than 14.7 ms to the last one. At 165 Hz that sent every third refresh, 55 fps.
  A fixed 60 fps schedule now gives each slot to the first refresh after it: 60.0 fps.
