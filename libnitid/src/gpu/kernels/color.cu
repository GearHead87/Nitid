// GPU colour conversion for decoded video. Compiled to PTX at build time (no CUDA runtime needed) and
// loaded through the driver API by gpu/kernels.cpp.
//
// Input: NVDEC output, semi-planar YUV 4:2:0: NV12 (8-bit) or P010/P016 (16-bit, MSB-aligned).
// Output: RGBA8, full range, same size.

struct YuvToRgb {
    float ry_cr, gy_cb, gy_cr, by_cb;  // R = Y + ry_cr*Cr, G = Y + gy_cb*Cb + gy_cr*Cr, B = Y + by_cb*Cb
    float y_off, y_scale, c_off, c_scale;  // normalised: Y' = (y - y_off) * y_scale, C = (c - c_off) * c_scale
};

__device__ __forceinline__ float load(const unsigned char* base, size_t pitch, int x, int y, int bytes, int comps, int c)
{
    const unsigned char* row = base + size_t(y) * pitch;
    if (bytes == 1) return row[x * comps + c] * (1.0f / 255.0f);
    return reinterpret_cast<const unsigned short*>(row)[x * comps + c] * (1.0f / 65535.0f);
}

__device__ __forceinline__ unsigned char to8(float v)
{
    v = fminf(fmaxf(v, 0.0f), 1.0f);
    return (unsigned char)(v * 255.0f + 0.5f);
}

extern "C" __global__ void yuv420sp_to_rgba(const unsigned char* y_plane, size_t y_pitch, const unsigned char* uv_plane,
                                            size_t uv_pitch, unsigned char* out, size_t out_pitch, int w, int h, int bytes,
                                            YuvToRgb m)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;

    const float Y = (load(y_plane, y_pitch, x, y, bytes, 1, 0) - m.y_off) * m.y_scale;

    // Chroma: 4:2:0, horizontally co-sited with even luma columns, vertically centred (MPEG-2/H.26x
    // default). Bilinear between the four nearest chroma samples.
    const int cw = (w + 1) / 2, ch = (h + 1) / 2;
    float cx = x * 0.5f, cy = y * 0.5f - 0.25f;
    int x0 = int(floorf(cx)), y0 = int(floorf(cy));
    float fx = cx - x0, fy = cy - y0;
    int x1 = min(x0 + 1, cw - 1), y1 = min(y0 + 1, ch - 1);
    x0 = max(x0, 0), y0 = max(y0, 0);
    float cb = 0, cr = 0;
    {
        float u00 = load(uv_plane, uv_pitch, x0, y0, bytes, 2, 0), v00 = load(uv_plane, uv_pitch, x0, y0, bytes, 2, 1);
        float u10 = load(uv_plane, uv_pitch, x1, y0, bytes, 2, 0), v10 = load(uv_plane, uv_pitch, x1, y0, bytes, 2, 1);
        float u01 = load(uv_plane, uv_pitch, x0, y1, bytes, 2, 0), v01 = load(uv_plane, uv_pitch, x0, y1, bytes, 2, 1);
        float u11 = load(uv_plane, uv_pitch, x1, y1, bytes, 2, 0), v11 = load(uv_plane, uv_pitch, x1, y1, bytes, 2, 1);
        float u0 = u00 + (u10 - u00) * fx, u1 = u01 + (u11 - u01) * fx;
        float v0 = v00 + (v10 - v00) * fx, v1 = v01 + (v11 - v01) * fx;
        cb = ((u0 + (u1 - u0) * fy) - m.c_off) * m.c_scale;
        cr = ((v0 + (v1 - v0) * fy) - m.c_off) * m.c_scale;
    }
    unsigned char* o = out + size_t(y) * out_pitch + size_t(x) * 4;
    o[0] = to8(Y + m.ry_cr * cr);
    o[1] = to8(Y + m.gy_cb * cb + m.gy_cr * cr);
    o[2] = to8(Y + m.by_cb * cb);
    o[3] = 255;
}

// Luma thumbnail for scene-cut detection: average of each `block` x `block` area, full range 0..255.
extern "C" __global__ void luma_thumbnail(const unsigned char* y_plane, size_t y_pitch, int w, int h, int bytes, int block,
                                          float y_off, float y_scale, unsigned char* out, int tw, int th)
{
    const int tx = blockIdx.x * blockDim.x + threadIdx.x;
    const int ty = blockIdx.y * blockDim.y + threadIdx.y;
    if (tx >= tw || ty >= th) return;
    float sum = 0;
    int n = 0;
    for (int dy = 0; dy < block; ++dy)
        for (int dx = 0; dx < block; ++dx) {
            int x = tx * block + dx, y = ty * block + dy;
            if (x < w && y < h) {
                sum += load(y_plane, y_pitch, x, y, bytes, 1, 0);
                ++n;
            }
        }
    out[ty * tw + tx] = to8((sum / max(n, 1) - y_off) * y_scale);
}

// Captured desktop frames (PipeWire): 4 bytes per pixel, B G R x (bgr = 1) or R G B x (bgr = 0), any row pitch
// -> RGBA8, alpha 255, tightly packed.
extern "C" __global__ void rgbx_to_rgba(const unsigned char* src, size_t src_pitch, unsigned char* out, int w, int h, int bgr)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const uchar4 p = *reinterpret_cast<const uchar4*>(src + size_t(y) * src_pitch + size_t(x) * 4);
    reinterpret_cast<uchar4*>(out)[size_t(y) * w + x] = bgr ? make_uchar4(p.z, p.y, p.x, 255) : make_uchar4(p.x, p.y, p.z, 255);
}

// --- Motion for DLSS (optical flow) ---------------------------------------------------------------------------------

// RGBA8 -> 8-bit luma (BT.601 weights), the optical flow engine's input.
extern "C" __global__ void rgba_to_luma(const uchar4* rgba, unsigned char* luma, int w, int h)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const uchar4 p = rgba[size_t(y) * w + x];
    luma[size_t(y) * w + x] = (unsigned char)(0.299f * p.x + 0.587f * p.y + 0.114f * p.z + 0.5f);
}

// Half-precision bits of f (round to nearest even; finite inputs only, no NaN handling needed for flow).
__device__ __forceinline__ unsigned short half_bits(float f)
{
    unsigned short h;
    asm("cvt.rn.f16.f32 %0, %1;" : "=h"(h) : "f"(f));
    return h;
}

// Optical flow grid (S10.5 fixed point pairs, one per `grid` x `grid` block, flow from the current frame to the
// previous one in pixels) -> per-pixel motion vectors, R16G16_SFLOAT, bilinear between block centres (nearest
// blocks made DLSS-G tear edges into 4x4 tiles in spike F1).
extern "C" __global__ void flow_to_motion(const short2* flow, int fw, int fh, int grid, unsigned int* motion, int w, int h,
                                          float scale)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const float gx = fminf(fmaxf((x + 0.5f) / grid - 0.5f, 0.0f), float(fw - 1));
    const float gy = fminf(fmaxf((y + 0.5f) / grid - 0.5f, 0.0f), float(fh - 1));
    const int x0 = int(gx), y0 = int(gy);
    const int x1 = min(x0 + 1, fw - 1), y1 = min(y0 + 1, fh - 1);
    const float ax = gx - x0, ay = gy - y0;
    const short2 a = flow[y0 * fw + x0], b = flow[y0 * fw + x1], c = flow[y1 * fw + x0], d = flow[y1 * fw + x1];
    const float vx = ((a.x * (1 - ax) + b.x * ax) * (1 - ay) + (c.x * (1 - ax) + d.x * ax) * ay) * (scale / 32.0f);
    const float vy = ((a.y * (1 - ax) + b.y * ax) * (1 - ay) + (c.y * (1 - ax) + d.y * ax) * ay) * (scale / 32.0f);
    motion[size_t(y) * w + x] = unsigned(half_bits(vx)) | (unsigned(half_bits(vy)) << 16);
}

// --- Output: RGBA8 -> NV12 for the video encoder (NVENC) ------------------------------------------------------------

// BT.709, limited range (16-235 / 16-240), the usual tagging for HD / UHD video. One thread per 2x2 block: four luma
// samples and one averaged chroma pair. w and h are even.
extern "C" __global__ void rgba_to_nv12(const uchar4* rgba, int src_w, int w, int h, unsigned char* y_plane, size_t y_pitch,
                                        unsigned char* uv_plane, size_t uv_pitch)
{
    const int bx = blockIdx.x * blockDim.x + threadIdx.x, by = blockIdx.y * blockDim.y + threadIdx.y;
    if (bx * 2 >= w || by * 2 >= h) return;
    float cb = 0, cr = 0;
    for (int dy = 0; dy < 2; ++dy)
        for (int dx = 0; dx < 2; ++dx) {
            const int x = bx * 2 + dx, y = by * 2 + dy;
            const uchar4 p = rgba[size_t(y) * src_w + x];
            const float r = p.x * (1.0f / 255.0f), g = p.y * (1.0f / 255.0f), b = p.z * (1.0f / 255.0f);
            const float yy = 0.2126f * r + 0.7152f * g + 0.0722f * b;
            y_plane[size_t(y) * y_pitch + x] = (unsigned char)(16.0f + 219.0f * yy + 0.5f);
            cb += (b - yy) / 1.8556f;
            cr += (r - yy) / 1.5748f;
        }
    unsigned char* uv = uv_plane + size_t(by) * uv_pitch + size_t(bx) * 2;
    uv[0] = (unsigned char)fminf(fmaxf(128.0f + 224.0f * (cb * 0.25f) + 0.5f, 0.0f), 255.0f);
    uv[1] = (unsigned char)fminf(fmaxf(128.0f + 224.0f * (cr * 0.25f) + 0.5f, 0.0f), 255.0f);
}

// --- Output: RGBA8 -> YUYV for the virtual camera (v4l2loopback) ----------------------------------------------------

// BT.601 limited range (what webcam YUYV is read as). The source (sw x sh) is scaled to fit (fx, fy, fw, fh) inside
// the w x h camera frame (bilinear), with black around it. One thread per two pixels (Y0 U Y1 V).
__device__ __forceinline__ float3 rgba_sample(const uchar4* src, int sw, int sh, float x, float y)
{
    x = fminf(fmaxf(x - 0.5f, 0.0f), float(sw - 1));
    y = fminf(fmaxf(y - 0.5f, 0.0f), float(sh - 1));
    const int x0 = int(x), y0 = int(y), x1 = min(x0 + 1, sw - 1), y1 = min(y0 + 1, sh - 1);
    const float ax = x - x0, ay = y - y0;
    const uchar4 a = src[size_t(y0) * sw + x0], b = src[size_t(y0) * sw + x1], c = src[size_t(y1) * sw + x0], d = src[size_t(y1) * sw + x1];
    const float k = 1.0f / 255.0f;
    return make_float3(((a.x * (1 - ax) + b.x * ax) * (1 - ay) + (c.x * (1 - ax) + d.x * ax) * ay) * k,
                       ((a.y * (1 - ax) + b.y * ax) * (1 - ay) + (c.y * (1 - ax) + d.y * ax) * ay) * k,
                       ((a.z * (1 - ax) + b.z * ax) * (1 - ay) + (c.z * (1 - ax) + d.z * ax) * ay) * k);
}

extern "C" __global__ void rgba_to_yuyv(const uchar4* src, int sw, int sh, unsigned char* dst, int w, int h, int fx, int fy, int fw,
                                        int fh)
{
    const int px = (blockIdx.x * blockDim.x + threadIdx.x) * 2, y = blockIdx.y * blockDim.y + threadIdx.y;
    if (px >= w || y >= h) return;
    float yy[2], cb = 0, cr = 0;
    for (int i = 0; i < 2; ++i) {
        const int x = px + i;
        float3 c = make_float3(0, 0, 0);
        if (x >= fx && x < fx + fw && y >= fy && y < fy + fh)
            c = rgba_sample(src, sw, sh, (x - fx + 0.5f) * float(sw) / fw, (y - fy + 0.5f) * float(sh) / fh);
        yy[i] = 0.299f * c.x + 0.587f * c.y + 0.114f * c.z;
        cb += (c.z - yy[i]) / 1.772f;
        cr += (c.x - yy[i]) / 1.402f;
    }
    unsigned char* o = dst + (size_t(y) * w + px) * 2;
    o[0] = (unsigned char)(16.0f + 219.0f * yy[0] + 0.5f);
    o[1] = (unsigned char)fminf(fmaxf(128.0f + 224.0f * cb * 0.5f + 0.5f, 0.0f), 255.0f);
    o[2] = (unsigned char)(16.0f + 219.0f * yy[1] + 0.5f);
    o[3] = (unsigned char)fminf(fmaxf(128.0f + 224.0f * cr * 0.5f + 0.5f, 0.0f), 255.0f);
}

// Subtitles burnt in (recording, camera, export): a premultiplied RGBA8 image (w x h) over the frame (dst_w wide,
// tightly packed) at (x, y): dst = src + dst * (1 - src alpha).
extern "C" __global__ void blend_premul(uchar4* dst, int dst_w, int dst_h, const uchar4* src, int x, int y, int w, int h)
{
    const int sx = blockIdx.x * blockDim.x + threadIdx.x, sy = blockIdx.y * blockDim.y + threadIdx.y;
    if (sx >= w || sy >= h) return;
    const int dx = x + sx, dy = y + sy;
    if (dx < 0 || dy < 0 || dx >= dst_w || dy >= dst_h) return;
    const uchar4 s = src[size_t(sy) * w + sx];
    if (s.w == 0) return;
    uchar4& d = dst[size_t(dy) * dst_w + dx];
    const unsigned inv = 255 - s.w;
    d = make_uchar4((unsigned char)(s.x + (d.x * inv + 127) / 255), (unsigned char)(s.y + (d.y * inv + 127) / 255),
                    (unsigned char)(s.z + (d.z * inv + 127) / 255), d.w);
}
