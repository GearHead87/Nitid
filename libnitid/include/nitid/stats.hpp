#pragma once

#include <array>
#include <cstdint>
#include <string>

namespace nitid {

// Average time per call of each pipeline stage, in milliseconds (wall clock, GPU work included).
struct StageTimes {
    double decode_ms = 0;     // decode + colour convert, on the decoder thread (per source frame)
    double upload_ms = 0;     // CPU frame -> GPU (per source frame)
    double upscale_ms = 0;    // upscaling or clean-up (per source frame)
    double frame_gen_ms = 0;  // VFX frame generation (per generated frame)
    double motion_ms = 0;     // optical flow motion vectors for DLSS (per source frame), 0 when not used
    double enhance_ms = 0;    // DLSS 5 round trip to the helper (per source frame), 0 when not used
    double enhance_gpu_ms = 0;  // of that, DLSS 5 itself on the GPU (all layers)
    std::array<double, 4> enhance_layer_gpu_ms{};  // per DLSS 5 layer (0: not running)
    double adjust_ms = 0;     // picture adjustments (per source frame), 0 when not used
    double output_ms = 0;     // copy to the display / CPU buffer (per output frame)
};

// Snapshot from Engine::stats(). Counters run since open() or reset_stats().
struct Stats {
    // Sizes
    std::uint32_t source_width = 0, source_height = 0;
    std::uint32_t work_width = 0, work_height = 0;      // size after upscaling (= frame gen size)
    std::uint32_t output_width = 0, output_height = 0;  // window / headless output size
    std::int32_t video_x = 0, video_y = 0;              // window output: where the picture is (pixels)
    std::uint32_t video_w = 0, video_h = 0;

    // What is actually running (a setting can be on but inactive, e.g. VSR when no upscale is needed).
    bool upscaler_active = false;
    bool frame_gen_active = false;
    std::string upscaler_note;    // why the upscaler is inactive, if it is
    std::string upscaler_mode;    // DLSS: "DLAA", "Quality 1.50x", "Performance 2.00x", ...
    std::string frame_gen_note;   // why frame gen is inactive, if it is
    bool cleanup_active = false;  // VFX denoise / deblur at the video's own size (instead of upscaling)
    std::string cleanup_note;     // why clean-up is inactive, if it was asked for
    bool enhance_active = false;  // DLSS 5 is running on the frames
    std::string enhance_note;     // DLSS 5 status: "starting ...", or why it isn't running
    bool enhance_before_upscale = false;  // DLSS 5 runs on the source frame (before upscaling)
    int enhance_layers = 0;       // DLSS 5 layers running
    bool recording = false;       // recording (Engine::start_recording)
    double record_s = 0;          // seconds recorded so far
    std::int64_t record_frames = 0;
    std::string record_path;
    bool camera_active = false;   // the virtual camera is on (Engine::start_camera)
    std::string camera_device;
    std::int64_t camera_frames = 0;
    std::string camera_note;      // why it stopped, if it did
    bool adjust_active = false;   // picture adjustments run on the frames
    std::string adjust_note;      // what of them can't be used (a LUT file that can't be read)

    // Rates
    double source_fps = 0;
    double display_hz = 0;        // window output: refresh rate used for pacing
    double output_fps = 0;        // measured over the last second

    // Counters
    std::uint64_t output_frames = 0;      // frames presented / produced
    std::uint64_t generated_frames = 0;   // of those, made by frame generation
    std::uint64_t source_frames = 0;      // real frames shown at least once
    std::uint64_t skipped_frames = 0;     // real frames never shown because playback fell behind
    std::uint64_t missed_refreshes = 0;   // window output: displayed later than one refresh
    std::uint64_t scene_cuts = 0;
    std::uint64_t late_frames = 0;        // window output: refreshes where a due frame was not ready in time
    // Frame gen one-per-refresh mode: a new frame every `frame_gen_stride` refreshes (1 = every refresh; more when
    // frame generation takes longer than a refresh). 0 = not in that mode.
    int frame_gen_stride = 0;
    // Generated frames sit at whole steps between real ones (DLSS frame gen): the multiplier in use (2..6), else 0.
    int frame_gen_multiplier = 0;
    int frame_gen_max_multiplier = 0;  // DLSS frame gen: the largest step this GPU allows (2 or 6); 0 = any moment

    double position_s = 0;                // playback position
    double speed = 1;                     // playback speed (0.12; 1 = normal)
    StageTimes avg;

    // Live input (screen capture)
    bool live = false;
    std::string capture_status;     // "waiting for the desktop (permission dialog)", "capturing 2560x1440 (DMA-BUF)", ...
    bool capture_failed = false;
    double capture_fps = 0;         // frames arriving per second (a still desktop sends few)
    double live_latency_ms = 0;     // from a frame arriving to it being on screen (smoothed)
    std::uint64_t capture_dropped = 0;  // arrived but replaced by a newer one before being shown

    // Sound (when the source has audio and it is playing)
    bool audio_active = false;
    double av_sync_ms = 0;          // audio minus picture, smoothed (+ = sound early); kept near 0 by resampling
    double av_sync_max_ms = 0;      // largest |av_sync_ms| since reset_stats(), excluding resyncs
    double audio_speed = 1;         // resampling ratio used to follow the picture
    double audio_latency_ms = 0;    // PipeWire's delay to the speakers
    double display_latency_ms = 0;  // present() to on screen
    std::uint64_t audio_resyncs = 0;    // jumps (start, seek, pause, stalls)
    std::uint64_t audio_underruns = 0;  // audio decoding fell behind
};

} // namespace nitid
