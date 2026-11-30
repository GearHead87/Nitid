#include "gpu/kernels.hpp"

#include "core/check.hpp"
#include "core/log.hpp"
#include "gpu/cuda_context.hpp"

#include <cmath>

#if NITID_HAVE_KERNELS
#include "nitid_kernels_ptx.h"  // generated: const char nitid_kernels_ptx[]
#endif

namespace nitid::gpu {

namespace {

struct YuvToRgb {
    float ry_cr, gy_cb, gy_cr, by_cb;
    float y_off, y_scale, c_off, c_scale;
};

YuvToRgb coefficients(ColorMatrix m, bool full_range)
{
    float kr = 0.2126f, kb = 0.0722f;  // BT.709
    if (m == ColorMatrix::Bt601) kr = 0.299f, kb = 0.114f;
    if (m == ColorMatrix::Bt2020) kr = 0.2627f, kb = 0.0593f;
    const float kg = 1.0f - kr - kb;
    YuvToRgb c{};
    c.ry_cr = 2.0f * (1.0f - kr);
    c.by_cb = 2.0f * (1.0f - kb);
    c.gy_cb = -2.0f * kb * (1.0f - kb) / kg;
    c.gy_cr = -2.0f * kr * (1.0f - kr) / kg;
    if (full_range) {
        c.y_off = 0, c.y_scale = 1, c.c_off = 0.5f, c.c_scale = 1;
    } else {
        c.y_off = 16.0f / 255.0f, c.y_scale = 255.0f / 219.0f, c.c_off = 128.0f / 255.0f, c.c_scale = 255.0f / 224.0f;
    }
    return c;
}

unsigned div_up(int a, int b) { return unsigned((a + b - 1) / b); }

} // namespace

Kernels::Kernels()
{
#if NITID_HAVE_KERNELS
    CUresult r = cuModuleLoadData(&module_, nitid_kernels_ptx);
    if (r != CUDA_SUCCESS) {
        log::warn("GPU colour conversion unavailable (PTX load failed: {}); using the CPU", int(r));
        module_ = nullptr;
        return;
    }
    if (cuModuleGetFunction(&yuv_to_rgba_, module_, "yuv420sp_to_rgba") != CUDA_SUCCESS ||
        cuModuleGetFunction(&luma_thumb_, module_, "luma_thumbnail") != CUDA_SUCCESS) {
        yuv_to_rgba_ = luma_thumb_ = nullptr;
        log::warn("GPU colour conversion unavailable (kernels missing); using the CPU");
    }
    if (cuModuleGetFunction(&rgbx_, module_, "rgbx_to_rgba") != CUDA_SUCCESS) rgbx_ = nullptr;
    if (cuModuleGetFunction(&nv12_, module_, "rgba_to_nv12") != CUDA_SUCCESS) nv12_ = nullptr;
    if (cuModuleGetFunction(&yuyv_, module_, "rgba_to_yuyv") != CUDA_SUCCESS) yuyv_ = nullptr;
    if (cuModuleGetFunction(&blend_, module_, "blend_premul") != CUDA_SUCCESS) blend_ = nullptr;
    if (cuModuleGetFunction(&luma_, module_, "rgba_to_luma") != CUDA_SUCCESS ||
        cuModuleGetFunction(&flow_, module_, "flow_to_motion") != CUDA_SUCCESS)
        luma_ = flow_ = nullptr;
#else
    log::info("built without nvcc: colour conversion runs on the CPU");
#endif
}

Kernels::~Kernels()
{
    if (module_) cuModuleUnload(module_);
}

void Kernels::yuv420sp_to_rgba(CUdeviceptr y, size_t y_pitch, CUdeviceptr uv, size_t uv_pitch, CUdeviceptr rgba,
                               size_t rgba_pitch, int w, int h, int bytes, ColorMatrix m, bool full_range, CUstream stream)
{
    YuvToRgb c = coefficients(m, full_range);
    void* args[] = {&y, &y_pitch, &uv, &uv_pitch, &rgba, &rgba_pitch, &w, &h, &bytes, &c};
    NITID_CU(cuLaunchKernel(yuv_to_rgba_, div_up(w, 32), div_up(h, 8), 1, 32, 8, 1, 0, stream, args, nullptr));
}

void Kernels::luma_thumbnail(CUdeviceptr y, size_t y_pitch, int w, int h, int bytes, int block, bool full_range,
                             CUdeviceptr out, int tw, int th, CUstream stream)
{
    float y_off = full_range ? 0.0f : 16.0f / 255.0f, y_scale = full_range ? 1.0f : 255.0f / 219.0f;
    void* args[] = {&y, &y_pitch, &w, &h, &bytes, &block, &y_off, &y_scale, &out, &tw, &th};
    NITID_CU(cuLaunchKernel(luma_thumb_, div_up(tw, 16), div_up(th, 16), 1, 16, 16, 1, 0, stream, args, nullptr));
}

void Kernels::rgbx_to_rgba(CUdeviceptr src, size_t pitch, CUdeviceptr rgba, int w, int h, bool bgr, CUstream stream)
{
    if (!rgbx_) failf("capture colour conversion kernel missing");
    int b = bgr ? 1 : 0;
    void* args[] = {&src, &pitch, &rgba, &w, &h, &b};
    NITID_CU(cuLaunchKernel(rgbx_, div_up(w, 32), div_up(h, 8), 1, 32, 8, 1, 0, stream, args, nullptr));
}

void Kernels::rgba_to_luma(CUdeviceptr rgba, CUdeviceptr luma, int w, int h, CUstream stream)
{
    void* args[] = {&rgba, &luma, &w, &h};
    NITID_CU(cuLaunchKernel(luma_, div_up(w, 32), div_up(h, 8), 1, 32, 8, 1, 0, stream, args, nullptr));
}

void Kernels::flow_to_motion(CUdeviceptr flow, int fw, int fh, int grid, CUdeviceptr motion, int w, int h, float scale,
                             CUstream stream)
{
    void* args[] = {&flow, &fw, &fh, &grid, &motion, &w, &h, &scale};
    NITID_CU(cuLaunchKernel(flow_, div_up(w, 32), div_up(h, 8), 1, 32, 8, 1, 0, stream, args, nullptr));
}

void Kernels::rgba_to_nv12(CUdeviceptr rgba, int src_w, int w, int h, CUdeviceptr y, size_t y_pitch, CUdeviceptr uv,
                           size_t uv_pitch, CUstream stream)
{
    if (!nv12_) failf("encoder colour conversion kernel missing");
    void* args[] = {&rgba, &src_w, &w, &h, &y, &y_pitch, &uv, &uv_pitch};
    NITID_CU(cuLaunchKernel(nv12_, div_up(w / 2, 16), div_up(h / 2, 16), 1, 16, 16, 1, 0, stream, args, nullptr));
}

void Kernels::blend_premul(CUdeviceptr frame, int dw, int dh, CUdeviceptr image, int x, int y, int w, int h, CUstream stream)
{
    if (!blend_) failf("subtitle blend kernel missing");
    void* args[] = {&frame, &dw, &dh, &image, &x, &y, &w, &h};
    NITID_CU(cuLaunchKernel(blend_, div_up(w, 32), div_up(h, 8), 1, 32, 8, 1, 0, stream, args, nullptr));
}

void Kernels::rgba_to_yuyv(CUdeviceptr rgba, int sw, int sh, CUdeviceptr yuyv, int w, int h, CUstream stream)
{
    if (!yuyv_) failf("camera colour conversion kernel missing");
    // Fit the source into w x h keeping its shape (even offsets / sizes for clean 4:2:2 pairs).
    int fw = w, fh = int(std::lround(double(w) * sh / sw));
    if (fh > h) fh = h, fw = int(std::lround(double(h) * sw / sh));
    fw &= ~1;
    int fx = ((w - fw) / 2) & ~1, fy = (h - fh) / 2;
    void* args[] = {&rgba, &sw, &sh, &yuyv, &w, &h, &fx, &fy, &fw, &fh};
    NITID_CU(cuLaunchKernel(yuyv_, div_up(w / 2, 16), div_up(h, 16), 1, 16, 16, 1, 0, stream, args, nullptr));
}

} // namespace nitid::gpu
