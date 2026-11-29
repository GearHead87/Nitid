# 0.8 step 5: Recording in the player

- **Result:** ✅ **F9, the "Rec" button, or `--record FILE` records the enhanced picture while it plays.**
  - **What is recorded:** upscaling, DLSS 5, picture adjustments and generated frames, without the on-screen controls, encoded with NVENC.
  - **Sound:** for a file, the file's sound is copied exactly in sync (offset 0.0 ms in every case).
  - **Pause:** pausing pauses the recording.
  - **Seek:** a seek saves and ends it.
  - **Live input:** screen capture records video only.
  - **Missed refreshes:** recording at 165 fps (frame generation at every refresh) costs at most a few, within this desktop's noise.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, 165 Hz
- **How to run:** `tests/v0.8/05-recording/run.sh` (uses the 0.4 GStreamer test pattern for live input: nothing from the desktop)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **Engine:** `Engine::start_recording()` works for window output too. The recorder opens with the next frame shown, at the work size (the
  picture before scaling to the window, without the overlay). Each new frame shown is encoded with its own time (variable frame rate):
  - **Files:** the time is the video's position, so a pause adds nothing and the copied sound matches. A seek, or the picture size
    changing, ends the recording (`last_recording().ended` says why).
  - **Live input:** the frame's arrival time, video only (screen capture has no sound in Nitid).
- **Recorder:**
  - **Own CUDA stream:** it never waits for the pipeline thread's GPU work.
  - **Faster preset:** NVENC preset p4 while playing (p5 for export).
- **Player:**
  - **Starting and stopping:** F9 (the new `record` action, configurable), a "Rec" / red "REC m:ss" button in the control bar (files and live input),
    `--record FILE` (record from the start).
  - **Options:** `--record-dir` (default `~/Videos/Nitid`, from `XDG_VIDEOS_DIR`), `--record-codec`, `--record-quality`.
  - **Feedback:** notices: "recording (F9 stops): ...", "saved ... (12.3 s, 45 MB)", and "recording saved (seeking ends a recording): ...".

## Results

### A. Recording while playing (sintel 1080p window, 8 s; two runs each)

| Frame gen | Missed refreshes, not recording | Missed, recording | Frames | Frame steps | Sound offset |
|---|---|---|---|---|---|
| VFX medium, every refresh | 0, 2 | 5, 0 | 1313–1314 (164 fps) | 6–7 ms | +0.0 ms (corr. 0.998) |
| off | 0, 0 | 0, 0 | 192 (24 fps) | 41–42 ms | +0.0 ms |

### B–D. Pause, seek, F9

| Case | Result |
|---|---|
| 2 s pause at 3 s, 10 s run | 8.06 s recorded, largest frame step 42 ms (the pause is left out), sound +0.0 ms |
| seek to 40 s at 4 s | "Recording ended (seeking ends a recording)", 4.05 s file, 0 decode errors |
| F9 at 2 s and at 5 s | `nitid-2026-11-29-160004.mkv`: 73 frames, 3.05 s, sound copied from 16.0 s |

### E. DLSS 5 + VFX frame gen + recording

Missed refreshes 1, 1 without recording and 1, 5 with it. The recording has 1204–1206 frames, and DLSS 5 stays at 5.0–5.1 ms per frame.

### F. Live input (synthetic 1280x720 at 60 fps on PipeWire, 6 s)

341 frames (about 58 fps) in 5.9 s, no sound stream. Frame steps are 16–17 ms, with one 283 ms step while the stream started.

![rec](rec-button.png)

The control bar while recording (Nitid's own window image, paused).
