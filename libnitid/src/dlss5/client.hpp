#pragma once

// DLSS 5 (DLSS Neural Rendering) for the pipeline, through nitid-dlss5-helper.exe under Proton (spikes S11, S12;
// protocol: libnitid/dlss5-helper/protocol.h).
//
// start() returns at once: Proton and the helper start on a background thread (about 0.7 s, or longer the first
// time while Proton sets up its prefix). Until the helper is ready, run() isn't called and frames pass unchanged.
// run() then sends one frame through DLSS NR and back, in place (about 4.6 ms at 1080p, 15 ms at 4K).
#include "dlss5/setup.hpp"
#include "gpu/cuda_context.hpp"

#include <atomic>
#include <mutex>
#include <string>
#include <thread>

struct NitidDlss5Shared;

namespace nitid::dlss5 {

// Read when the effect is created: changing any of them re-creates it (~0.1 s).
struct Tuning {
    unsigned style = 0;        // 0 default, 1 natural, 2 cinematic
    float intensity = 1.0f;    // 0..1
    bool operator==(const Tuning&) const = default;
};

class Client {
public:
    Client(gpu::CudaContext& cuda, Setup setup);
    ~Client();
    Client(const Client&) = delete;
    Client& operator=(const Client&) = delete;

    enum class State { Starting, Ready, Failed };

    // Frames up to max_w x max_h. Starts the helper in the background.
    void start(uint32_t max_w, uint32_t max_h);
    State state() const { return state_.load(); }
    std::string note() const;  // status / failure reason
    bool fits(uint32_t w, uint32_t h) const { return w <= max_w_ && h <= max_h_; }

    // Ready only: runs DLSS NR on `frame` (CUDA, w x h RGBA8, written by work on cuda.stream) in place. The result is
    // copied back on cuda.stream. Returns false if it failed (state() is then Failed, `frame` unchanged).
    bool run(CUdeviceptr frame, uint32_t w, uint32_t h, bool reset, const Tuning& t);
    float gpu_ms() const { return gpu_ms_; }  // DLSS NR's own time of the last run()
    bool created() const { return created_; } // the last run() (re)created the effect

private:
    void launch();  // the background thread
    void fail(std::string why);
    void stop();

    gpu::CudaContext& cuda_;
    Setup setup_;
    uint32_t max_w_ = 0, max_h_ = 0;
    std::atomic<State> state_{State::Starting};
    std::atomic<bool> abort_{false};
    mutable std::mutex mu_;
    std::string note_;
    std::thread thread_;
    int child_ = -1;  // pid of the `proton` process (process group leader)
    NitidDlss5Shared* sh_ = nullptr;
    size_t map_size_ = 0;
    uint8_t* frames_ = nullptr;
    bool registered_ = false;  // frames_ registered with CUDA
    float gpu_ms_ = 0;
    bool created_ = false;
};

} // namespace nitid::dlss5
