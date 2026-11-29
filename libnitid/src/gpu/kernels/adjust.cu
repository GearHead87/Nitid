// Picture adjustments on RGBA8 frames (Settings::adjust, 0.8): FXAA anti-aliasing and colour grading (brightness,
// contrast, saturation, gamma, temperature, a 3D LUT). Sharpening uses FSR 1's RCAS from scale.cu.
// Compiled to PTX at build time and loaded through the driver API by gpu/adjuster.cpp. Written for Nitid.
//
// Frames are tightly packed RGBA8 (pitch = width * 4), display-referred (gamma) colour.

__device__ __forceinline__ float3 rgb_at(const uchar4* img, int w, int h, int x, int y)
{
    x = min(max(x, 0), w - 1);
    y = min(max(y, 0), h - 1);
    const uchar4 p = img[size_t(y) * w + x];
    return make_float3(p.x * (1.0f / 255.0f), p.y * (1.0f / 255.0f), p.z * (1.0f / 255.0f));
}

__device__ __forceinline__ float luma_of(float3 c) { return 0.299f * c.x + 0.587f * c.y + 0.114f * c.z; }

// Bilinear sample at pixel coordinates (pixel centres at x + 0.5).
__device__ float3 rgb_bilinear(const uchar4* img, int w, int h, float fx, float fy)
{
    fx -= 0.5f, fy -= 0.5f;
    const int x0 = int(floorf(fx)), y0 = int(floorf(fy));
    const float ax = fx - x0, ay = fy - y0;
    const float3 a = rgb_at(img, w, h, x0, y0), b = rgb_at(img, w, h, x0 + 1, y0);
    const float3 c = rgb_at(img, w, h, x0, y0 + 1), d = rgb_at(img, w, h, x0 + 1, y0 + 1);
    const float3 top = make_float3(a.x + (b.x - a.x) * ax, a.y + (b.y - a.y) * ax, a.z + (b.z - a.z) * ax);
    const float3 bot = make_float3(c.x + (d.x - c.x) * ax, c.y + (d.y - c.y) * ax, c.z + (d.z - c.z) * ax);
    return make_float3(top.x + (bot.x - top.x) * ay, top.y + (bot.y - top.y) * ay, top.z + (bot.z - top.z) * ay);
}

__device__ __forceinline__ float luma_bilinear(const uchar4* img, int w, int h, float fx, float fy)
{
    return luma_of(rgb_bilinear(img, w, h, fx, fy));
}

__device__ __forceinline__ unsigned char to8(float v) { return (unsigned char)(fminf(fmaxf(v, 0.0f), 1.0f) * 255.0f + 0.5f); }

// --- FXAA ---------------------------------------------------------------------------------------------------------
// Fast approximate anti-aliasing (after Timothy Lottes' FXAA 3.11 "quality" algorithm): find edges by local luma
// contrast, decide whether the edge runs horizontally or vertically, walk along it in both directions to find its
// ends, and shift the sample across the edge in proportion to where the pixel lies on it; plus a sub-pixel blend for
// single-pixel features.

#define FXAA_EDGE_MIN 0.0312f    // ignore contrast below this (dark areas)
#define FXAA_EDGE_REL 0.125f     // ... and below this fraction of the local maximum
#define FXAA_SUBPIX 0.75f        // amount of sub-pixel blending
#define FXAA_STEPS 12

__constant__ float kFxaaStep[FXAA_STEPS] = {1.0f, 1.0f, 1.0f, 1.0f, 1.0f, 1.5f, 2.0f, 2.0f, 2.0f, 2.0f, 4.0f, 8.0f};

extern "C" __global__ void adjust_fxaa(const uchar4* src, uchar4* dst, int w, int h)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const size_t i = size_t(y) * w + x;
    const float3 cm = rgb_at(src, w, h, x, y);
    const float lm = luma_of(cm);
    const float ln = luma_of(rgb_at(src, w, h, x, y - 1)), ls = luma_of(rgb_at(src, w, h, x, y + 1));
    const float lw = luma_of(rgb_at(src, w, h, x - 1, y)), le = luma_of(rgb_at(src, w, h, x + 1, y));
    const float lmin = fminf(lm, fminf(fminf(ln, ls), fminf(lw, le)));
    const float lmax = fmaxf(lm, fmaxf(fmaxf(ln, ls), fmaxf(lw, le)));
    const float range = lmax - lmin;
    if (range < fmaxf(FXAA_EDGE_MIN, lmax * FXAA_EDGE_REL)) {
        dst[i] = src[i];
        return;
    }
    const float lnw = luma_of(rgb_at(src, w, h, x - 1, y - 1)), lne = luma_of(rgb_at(src, w, h, x + 1, y - 1));
    const float lsw = luma_of(rgb_at(src, w, h, x - 1, y + 1)), lse = luma_of(rgb_at(src, w, h, x + 1, y + 1));

    // Edge direction.
    // A horizontal edge shows as a change from top to bottom (second difference across rows), a vertical one as a
    // change from left to right.
    const float edge_h = fabsf(lnw + lsw - 2.0f * lw) + 2.0f * fabsf(ln + ls - 2.0f * lm) + fabsf(lne + lse - 2.0f * le);
    const float edge_v = fabsf(lnw + lne - 2.0f * ln) + 2.0f * fabsf(lw + le - 2.0f * lm) + fabsf(lsw + lse - 2.0f * ls);
    const bool horizontal = edge_h >= edge_v;

    // Which side of the edge has the steeper gradient.
    const float l1 = horizontal ? ln : lw, l2 = horizontal ? ls : le;
    const float g1 = l1 - lm, g2 = l2 - lm;
    const bool steep1 = fabsf(g1) >= fabsf(g2);
    const float grad_scaled = 0.25f * fmaxf(fabsf(g1), fabsf(g2));
    float step = steep1 ? -1.0f : 1.0f;  // across the edge, in pixels
    const float local_avg = 0.5f * ((steep1 ? l1 : l2) + lm);

    // Start half a pixel across, on the edge itself.
    float ux = x + 0.5f, uy = y + 0.5f;
    if (horizontal) uy += step * 0.5f;
    else ux += step * 0.5f;
    const float ox = horizontal ? 1.0f : 0.0f, oy = horizontal ? 0.0f : 1.0f;  // along the edge

    // Walk both ways until the luma leaves the edge's average.
    float p1x = ux - ox, p1y = uy - oy, p2x = ux + ox, p2y = uy + oy;
    float e1 = luma_bilinear(src, w, h, p1x, p1y) - local_avg, e2 = luma_bilinear(src, w, h, p2x, p2y) - local_avg;
    bool done1 = fabsf(e1) >= grad_scaled, done2 = fabsf(e2) >= grad_scaled;
    for (int k = 1; k < FXAA_STEPS && !(done1 && done2); ++k) {
        if (!done1) {
            p1x -= ox * kFxaaStep[k], p1y -= oy * kFxaaStep[k];
            e1 = luma_bilinear(src, w, h, p1x, p1y) - local_avg;
            done1 = fabsf(e1) >= grad_scaled;
        }
        if (!done2) {
            p2x += ox * kFxaaStep[k], p2y += oy * kFxaaStep[k];
            e2 = luma_bilinear(src, w, h, p2x, p2y) - local_avg;
            done2 = fabsf(e2) >= grad_scaled;
        }
    }
    const float d1 = horizontal ? (x + 0.5f - p1x) : (y + 0.5f - p1y);
    const float d2 = horizontal ? (p2x - x - 0.5f) : (p2y - y - 0.5f);
    const bool dir1 = d1 < d2;
    const float dist = fminf(d1, d2), thickness = d1 + d2;
    const float pixel_offset = -dist / thickness + 0.5f;
    const bool center_smaller = lm < local_avg;
    const bool right_variation = ((dir1 ? e1 : e2) < 0.0f) != center_smaller;
    float offset = right_variation ? pixel_offset : 0.0f;

    // Sub-pixel aliasing (single-pixel features).
    const float avg = (1.0f / 12.0f) * (2.0f * (ln + ls + lw + le) + lnw + lne + lsw + lse);
    const float s1 = fminf(fmaxf(fabsf(avg - lm) / range, 0.0f), 1.0f);
    const float s2 = (-2.0f * s1 + 3.0f) * s1 * s1;
    offset = fmaxf(offset, s2 * s2 * FXAA_SUBPIX);

    float fx = x + 0.5f, fy = y + 0.5f;
    if (horizontal) fy += offset * step;
    else fx += offset * step;
    const float3 c = rgb_bilinear(src, w, h, fx, fy);
    dst[i] = make_uchar4(to8(c.x), to8(c.y), to8(c.z), src[i].w);
}

// --- Colour grading -------------------------------------------------------------------------------------------------

struct Grade {
    float brightness;    // added (-1..1)
    float contrast;      // S-curve strength (1 = unchanged)
    float saturation;    // 1 = unchanged, 0 = grey
    float inv_gamma;     // 1 / gamma
    float temp_r, temp_b;  // temperature: red and blue gains
    float lut_strength;  // 0..1
    int lut_size;        // N of an N x N x N LUT (0 = none)
};

// lut: N^3 RGB float triples, red fastest (the .cube order), input 0..1.
__device__ float3 lut_sample(const float* lut, int n, float3 c)
{
    const float s = float(n - 1);
    const float fr = fminf(fmaxf(c.x, 0.0f), 1.0f) * s, fg = fminf(fmaxf(c.y, 0.0f), 1.0f) * s,
                fb = fminf(fmaxf(c.z, 0.0f), 1.0f) * s;
    const int r0 = min(int(fr), n - 2 < 0 ? 0 : n - 2), g0 = min(int(fg), n - 2 < 0 ? 0 : n - 2),
              b0 = min(int(fb), n - 2 < 0 ? 0 : n - 2);
    const float ar = fr - r0, ag = fg - g0, ab = fb - b0;
    float3 out = make_float3(0, 0, 0);
    for (int k = 0; k < 8; ++k) {
        const int dr = k & 1, dg = (k >> 1) & 1, db = (k >> 2) & 1;
        const float wgt = (dr ? ar : 1 - ar) * (dg ? ag : 1 - ag) * (db ? ab : 1 - ab);
        const size_t idx = (size_t(b0 + db) * n * n + size_t(g0 + dg) * n + size_t(r0 + dr)) * 3;
        out.x += wgt * lut[idx], out.y += wgt * lut[idx + 1], out.z += wgt * lut[idx + 2];
    }
    return out;
}

__device__ __forceinline__ float s_curve(float x, float k)
{
    x = fminf(fmaxf(x, 0.0f), 1.0f);
    return x < 0.5f ? 0.5f * powf(2.0f * x, k) : 1.0f - 0.5f * powf(2.0f * (1.0f - x), k);
}

extern "C" __global__ void adjust_grade(uchar4* img, int w, int h, Grade g, const float* lut)
{
    const int x = blockIdx.x * blockDim.x + threadIdx.x;
    const int y = blockIdx.y * blockDim.y + threadIdx.y;
    if (x >= w || y >= h) return;
    const size_t i = size_t(y) * w + x;
    const uchar4 p = img[i];
    float3 c = make_float3(p.x * (1.0f / 255.0f), p.y * (1.0f / 255.0f), p.z * (1.0f / 255.0f));
    c.x *= g.temp_r, c.z *= g.temp_b;
    // Contrast: an S-curve through black, mid grey and white (nothing clips; 1 = unchanged, 0 = flat grey).
    if (g.contrast != 1.0f) c = make_float3(s_curve(c.x, g.contrast), s_curve(c.y, g.contrast), s_curve(c.z, g.contrast));
    c = make_float3(c.x + g.brightness, c.y + g.brightness, c.z + g.brightness);
    const float l = luma_of(c);
    c = make_float3(l + (c.x - l) * g.saturation, l + (c.y - l) * g.saturation, l + (c.z - l) * g.saturation);
    c = make_float3(fminf(fmaxf(c.x, 0.0f), 1.0f), fminf(fmaxf(c.y, 0.0f), 1.0f), fminf(fmaxf(c.z, 0.0f), 1.0f));
    if (g.inv_gamma != 1.0f) c = make_float3(powf(c.x, g.inv_gamma), powf(c.y, g.inv_gamma), powf(c.z, g.inv_gamma));
    if (g.lut_size >= 2 && lut) {
        const float3 t = lut_sample(lut, g.lut_size, c);
        c = make_float3(c.x + (t.x - c.x) * g.lut_strength, c.y + (t.y - c.y) * g.lut_strength,
                        c.z + (t.z - c.z) * g.lut_strength);
    }
    img[i] = make_uchar4(to8(c.x), to8(c.y), to8(c.z), p.w);
}
