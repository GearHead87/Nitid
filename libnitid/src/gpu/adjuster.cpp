#include "gpu/adjuster.hpp"

#include "core/check.hpp"
#include "core/log.hpp"

#include <algorithm>
#include <cmath>

#if NITID_HAVE_KERNELS
#include "nitid_adjust_ptx.h"  // generated: const char nitid_adjust_ptx[]
#include "nitid_scale_ptx.h"   // RCAS
#endif

namespace nitid::gpu {

namespace {
unsigned div_up(uint32_t a, uint32_t b) { return unsigned((a + b - 1) / b); }

struct Grade {  // = adjust.cu
    float brightness, contrast, saturation, inv_gamma, temp_r, temp_b, lut_strength;
    int lut_size;
};
} // namespace

Adjuster::Adjuster()
{
#if NITID_HAVE_KERNELS
    if (cuModuleLoadData(&module_, nitid_adjust_ptx) != CUDA_SUCCESS ||
        cuModuleLoadData(&scale_module_, nitid_scale_ptx) != CUDA_SUCCESS) {
        log::warn("picture adjustments unavailable (PTX load failed)");
        return;
    }
    if (cuModuleGetFunction(&fxaa_, module_, "adjust_fxaa") != CUDA_SUCCESS ||
        cuModuleGetFunction(&grade_, module_, "adjust_grade") != CUDA_SUCCESS ||
        cuModuleGetFunction(&rcas_, scale_module_, "fsr_rcas") != CUDA_SUCCESS) {
        fxaa_ = grade_ = rcas_ = nullptr;
        log::warn("picture adjustments unavailable (kernels missing)");
    }
#endif
}

Adjuster::~Adjuster()
{
    if (module_) cuModuleUnload(module_);
    if (scale_module_) cuModuleUnload(scale_module_);
}

std::string Adjuster::configure(const Adjust& a, uint32_t w, uint32_t h)
{
    a_ = a;
    w_ = w, h_ = h;
    if (!available()) {
        active_ = false;
        return a.active() ? "picture adjustments are not in this build" : "";
    }
    if (a.lut != lut_path_) {
        lut_path_ = a.lut;
        lut_note_.clear();
        lut_size_ = 0;
        lut_ = {};
        if (!a.lut.empty()) {
            CubeLut lut;
            std::string err;
            if (load_cube_lut(a.lut, lut, err)) {
                lut_ = CudaBuffer(lut.rgb.size() * sizeof(float));
                NITID_CU(cuMemcpyHtoD(lut_.ptr(), lut.rgb.data(), lut.rgb.size() * sizeof(float)));
                lut_size_ = lut.size;
                log::info("LUT: {} ({}^3)", a.lut, lut.size);
            } else {
                lut_note_ = "LUT not used: " + err;
                log::error("{}", lut_note_);
            }
        }
    }
    const bool neighbourhood = a.anti_alias != AntiAlias::Off || a.sharpen > 0;
    if (neighbourhood && temp_.size() != size_t(w) * h * 4) temp_ = CudaBuffer(size_t(w) * h * 4);
    if (!neighbourhood) temp_ = {};
    active_ = neighbourhood || a.colour() || lut_size_ > 0;
    return lut_note_;
}

void Adjuster::run(CUdeviceptr frame, CUstream stream)
{
    if (!active_) return;
    int w = int(w_), h = int(h_);
    const unsigned gx = div_up(w_, 16), gy = div_up(h_, 16);
    // Neighbourhood passes read one buffer and write the other: frame -> temp, then back.
    if (a_.anti_alias == AntiAlias::Fxaa) {
        CUdeviceptr src = frame, dst = temp_.ptr();
        void* args[] = {&src, &dst, &w, &h};
        NITID_CU(cuLaunchKernel(fxaa_, gx, gy, 1, 16, 16, 1, 0, stream, args, nullptr));
        NITID_CU(cuMemcpyDtoDAsync(frame, temp_.ptr(), size_t(w) * h * 4, stream));
    }
    if (a_.sharpen > 0) {
        CUdeviceptr src = frame, dst = temp_.ptr();
        float sharp = std::clamp(a_.sharpen, 0.0f, 1.0f);
        void* args[] = {&src, &dst, &w, &h, &sharp};
        NITID_CU(cuLaunchKernel(rcas_, gx, gy, 1, 16, 16, 1, 0, stream, args, nullptr));
        NITID_CU(cuMemcpyDtoDAsync(frame, temp_.ptr(), size_t(w) * h * 4, stream));
    }
    if (a_.colour() || lut_size_ > 0) {
        Grade g{};
        g.brightness = std::clamp(a_.brightness, -0.5f, 0.5f);
        g.contrast = std::clamp(a_.contrast, 0.0f, 2.0f);
        g.saturation = std::clamp(a_.saturation, 0.0f, 2.0f);
        g.inv_gamma = 1.0f / std::clamp(a_.gamma, 0.2f, 5.0f);
        const float t = std::clamp(a_.temperature, -1.0f, 1.0f);
        g.temp_r = 1.0f + 0.15f * t;
        g.temp_b = 1.0f - 0.15f * t;
        g.lut_strength = std::clamp(a_.lut_strength, 0.0f, 1.0f);
        g.lut_size = lut_size_;
        CUdeviceptr img = frame, lut = lut_size_ ? lut_.ptr() : 0;
        void* args[] = {&img, &w, &h, &g, &lut};
        NITID_CU(cuLaunchKernel(grade_, gx, gy, 1, 16, 16, 1, 0, stream, args, nullptr));
    }
}

} // namespace nitid::gpu
