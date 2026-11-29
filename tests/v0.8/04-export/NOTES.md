# 0.8 step 4: nitid-cli export (NVENC)

- **Result:** ✅ **`nitid-cli export` renders a video through Nitid and saves it with NVENC.**
  - **Pipeline:** upscaling, DLSS 5, picture adjustments, frame generation and presets.
  - **Sound:** copied from the source, sample-exact (offset 0.0 / −0.4 ms).
  - **Picture:** within 48–53 dB of a lossless render.
  - **Formats:** HEVC, H.264 and AV1 in MKV, MP4 or MOV.
  - **Speed:** 20x real time at 1080p, 5x for a 4K upscale, 7.5x with DLSS 5.
  - **Release build:** the Docker-built tarball's own FFmpeg now has NVENC and exports as well.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080; FFmpeg 9.1 (system for the developer build, bundled r2 for the tarball)
- **How to run:** `tests/v0.8/04-export/run.sh` ([av_offset.py](av_offset.py) measures the sound offset)
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was built

- **`output::Recorder`** ([recorder.cpp](../../../libnitid/src/output/recorder.cpp)):
  - **Encoder:** NVENC (`h264_nvenc`, `hevc_nvenc`, `av1_nvenc`) through libavcodec, on FFmpeg CUDA frames made on Nitid's own CUDA context.
  - **No CPU copy:** each output frame goes RGBA → NV12 (BT.709 limited range, a new kernel in `color.cu`) straight into an encoder frame.
  - **Encoder settings:** preset p5, tune hq; constant quality (`--quality`, CQ) or an average bitrate (`--bitrate`).
  - **Tags:** BT.709. A keyframe every 2 s; MP4 / MOV get `faststart`.
  - **Sound:** the file's best audio stream, copied packet by packet from the export's start (no re-encoding) and interleaved with the video.
    It ends with the video.
- **Engine API:** `Engine::start_recording(RecordOptions)`, `stop_recording() → RecordResult`, `recording()` (headless output for now; window
  recording is step 5); `VideoCodec`, `parse_video_codec()`.
- **`nitid-cli export <file> -o out.mkv`:**
  - **Options:** every settings option (shared with the player, including `--preset`), plus `--size` / `--scale`, `--start`, `--duration`, `--frames`,
    `--codec`, `--quality`, `--bitrate`, `--no-audio`.
  - **Output:** a progress line (frames, fps, time left), then a summary table.
  - **Defaults:** VSR high, no frame generation (the source's frame rate).
- **Release build:** the bundled FFmpeg gets `--enable-nvenc` and only the NVENC encoders and the MKV / MP4 / MOV muxers (deps stamp r2). It is still LGPL;
  NVENC's library is opened at run time from the driver.

## Results

### A. Picture (96 frames from 14 s; export vs a lossless render of the same frames)

| Quality (CQ) | Size (4 s) | PSNR Y / U / V |
|---|---|---|
| 18 | 2.1 MB | 52.9 / 57.7 / 57.2 dB |
| 23 (default) | 1.1 MB | 50.8 / 56.0 / 55.5 dB |
| 30 | 0.5 MB | 47.7 / 53.9 / 53.3 dB |

- **Colour.** The mean difference of about −0.5 / 255 per channel comes from decoding 4:2:0 back to RGB: FFmpeg's own lossless 4:2:0 round trip of the same frames
  shows the same bias (−0.66 / −0.90 / −0.64).

### B. Sound

| From | Video | Sound ends | Offset vs the source | Correlation |
|---|---|---|---|---|
| 14 s, 8 s | 8.000 s | 8.016 s | +0.0 ms | 0.998 |
| 31.5 s, 8 s | 8.000 s | 8.009 s | −0.4 ms | 0.982 |

- **Video alignment.** The export's first frame is the source frame at exactly 14.0 s (frame 336).
- **Fixed in this step:**
  - **Measurement.** At first the measured offset was −9 to −16 ms. That was the measurement: decoded PCM starts at the first copied packet, up to one AAC frame after the cut.
    It is now padded from time 0 (`aresample=first_pts=0`).
  - **Sound past the end.** The sound ran up to 0.35 s past the video's end because it was written half a second ahead. It now follows the video,
    and the last packet ends within one AAC frame of the end.

### C. Containers and codecs

hevc / h264 / av1 × .mkv / .mp4 / .mov: all have 48 frames at 24 fps, AAC sound, BT.709 tags and 0 decode errors.

### D. Speed (10 s of sintel)

| Job | Output | Real time |
|---|---|---|
| 1080p, no upscaling | HEVC 1080p 24 fps | 20x |
| VFX frame gen high 2x | 1080p 48 fps | 4.5x |
| VSR high to 4K | 2160p 24 fps | 5.2x |
| 4K + VFX 2x | 2160p 48 fps | 2.7x |
| DLSS 5 | 1080p 24 fps | 7.5x |
| FXAA + sharpen + colour + LUT | 1080p 24 fps | 20x |
| `--preset` (frame gen 2x + picture) | 1080p 48 fps | 4.5x |

### E. Errors and edge cases

- **Unknown extension** (`.xyz`): "can't tell the container ... (use .mkv, .mp4 or .mov)", exit 1.
- **PCM sound into MP4:** works; FFmpeg 9.1's MP4 takes it. If a format can't hold a sound, the message says to use .mkv or `--no-audio`.
- **`--no-audio`:** sound "off".

### F. Release tarball

- **Library check:** the Docker-built tarball's bundled libavcodec resolves every library.
- **Export:** `nitid-cli export ... -o rel.mp4` gives HEVC 96 frames with AAC and 0 decode errors.
