#pragma once

// Virtual camera: sends Nitid's picture to a v4l2loopback device (/dev/videoN), so other apps (browsers, OBS,
// Discord, Zoom) can use it as a webcam. YUYV (BT.601 limited, the usual webcam format), a fixed size (the picture
// is scaled to fit, with black bars), at most max_fps frames per second. The conversion runs on its own CUDA stream.
#include "gpu/cuda_context.hpp"
#include "gpu/kernels.hpp"

#include <cstdint>
#include <string>

namespace nitid::output {

class V4l2Camera {
public:
    // Opens `device` (empty: the first v4l2loopback device) and sets its format. Throws nitid::Error with what to do
    // (e.g. "load v4l2loopback: sudo modprobe v4l2loopback ...").
    V4l2Camera(gpu::CudaContext& cuda, gpu::Kernels& kernels, const std::string& device, uint32_t width, uint32_t height,
               double max_fps);
    ~V4l2Camera();
    V4l2Camera(const V4l2Camera&) = delete;
    V4l2Camera& operator=(const V4l2Camera&) = delete;

    // One frame (rgba: src_w x src_h, complete). Frames closer than 1 / max_fps to the last one sent are skipped.
    // t_s: the frame's time in seconds (any clock).
    void send(CUdeviceptr rgba, uint32_t src_w, uint32_t src_h, double t_s);
    int64_t frames() const { return frames_; }
    const std::string& device() const { return device_; }
    uint32_t width() const { return w_; }
    uint32_t height() const { return h_; }

    static std::string find_loopback();  // the "Nitid Camera" v4l2loopback device, else the first, or ""

private:
    gpu::CudaContext& cuda_;
    gpu::Kernels& kernels_;
    std::string device_;
    int fd_ = -1;
    uint32_t w_ = 0, h_ = 0;
    double period_ = 0;        // 1 / max_fps
    double next_due_ = -1e9;   // the next frame is sent at the first send() at or after this time
    int64_t frames_ = 0;
    CUstream stream_ = nullptr;
    gpu::CudaBuffer yuyv_;
    void* host_ = nullptr;  // pinned
};

} // namespace nitid::output
