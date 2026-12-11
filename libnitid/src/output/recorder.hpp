#pragma once

// Encodes Nitid's output frames to a video file with NVENC (through libavcodec), with no CPU copy: each RGBA frame is
// converted to NV12 (BT.709) by a CUDA kernel straight into an encoder input frame (FFmpeg's CUDA frames on Nitid's
// own CUDA context). The sound can be copied from a file (export). Used by Engine::start_recording().
#include "gpu/cuda_context.hpp"
#include "gpu/kernels.hpp"

#include <nitid/engine.hpp>

#include <cstdint>
#include <memory>
#include <string>

namespace nitid::output {

struct RecorderConfig {
    RecordOptions options;
    uint32_t width = 0, height = 0;  // frame size (odd sizes lose their last row / column: NVENC wants even)
    double fps = 0;                  // frame rate: exact for constant-rate recording, the nominal rate otherwise
    bool constant_rate = true;       // timestamps from the frame count (export), else from add()'s time (window)
    std::string audio_file;          // copy this file's sound ("" = none) ...
    double audio_from_s = 0;         // ... from this point of the file on
    int audio_stream = -1;           // ... this sound track (AudioTrack::id; -1: the file's default)
    const char* preset = "p5";       // NVENC preset: p5 for export, faster for recording while playing
};

class Recorder {
public:
    // Opens the file and the encoder. Throws nitid::Error (unknown container, no NVENC, the sound doesn't fit, ...).
    Recorder(gpu::CudaContext& cuda, gpu::Kernels& kernels, const RecorderConfig& config);
    ~Recorder();
    Recorder(const Recorder&) = delete;
    Recorder& operator=(const Recorder&) = delete;

    // One frame: rgba is src_w pixels wide (tightly packed), at least width x height, complete (no GPU work pending
    // on it). Converted on the recorder's own CUDA stream, so recording never waits for other threads' GPU work.
    // t_s: seconds since the recording started (used when not constant_rate).
    void add(CUdeviceptr rgba, uint32_t src_w, double t_s);
    // Flushes the encoder, writes the rest of the sound and closes the file.
    RecordResult finish();
    int64_t frames() const { return frames_; }

private:
    struct Av;
    void drain(bool flush);
    void write_audio_until(double t_s);  // copies sound packets up to t_s (seconds of the recording)
    gpu::CudaContext& cuda_;
    gpu::Kernels& kernels_;
    CUstream stream_ = nullptr;
    RecorderConfig cfg_;
    std::unique_ptr<Av> av_;
    int64_t frames_ = 0;
    double last_t_ = 0;
    bool finished_ = false;
    std::string audio_note_;
};

} // namespace nitid::output
