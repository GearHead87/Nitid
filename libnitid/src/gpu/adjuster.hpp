#pragma once

// Picture adjustments (Settings::adjust) on RGBA8 GPU frames, in place: FXAA, sharpening (FSR 1's RCAS), colour
// grading and a 3D LUT. Nitid's own CUDA kernels (gpu/kernels/adjust.cu, and RCAS from scale.cu).
#include "core/cube_lut.hpp"
#include "gpu/cuda_context.hpp"

#include <nitid/settings.hpp>

#include <cstdint>
#include <string>

namespace nitid::gpu {

class Adjuster {
public:
    Adjuster();  // loads the kernels into the current CUDA context
    ~Adjuster();
    Adjuster(const Adjuster&) = delete;
    Adjuster& operator=(const Adjuster&) = delete;

    bool available() const { return grade_ != nullptr; }

    // Takes the settings for frames of w x h (loads the LUT file when it changed). Returns a note if part of it
    // can't be used (the LUT file); the rest still runs. Cheap when nothing changed.
    std::string configure(const Adjust& a, uint32_t w, uint32_t h);
    bool active() const { return active_; }
    // Applies them to `frame` (w x h RGBA8, tightly packed) in place, queued on `stream`.
    void run(CUdeviceptr frame, CUstream stream);

private:
    CUmodule module_ = nullptr, scale_module_ = nullptr;
    CUfunction fxaa_ = nullptr, grade_ = nullptr, rcas_ = nullptr;
    Adjust a_;
    std::string lut_path_, lut_note_;
    int lut_size_ = 0;
    CudaBuffer lut_;
    CudaBuffer temp_;
    uint32_t w_ = 0, h_ = 0;
    bool active_ = false;
};

} // namespace nitid::gpu
