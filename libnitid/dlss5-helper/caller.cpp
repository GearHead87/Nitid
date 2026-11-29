// nvngx.dll for the DLSS 5 helper (see caller.h). Our own code, written from the facts in
// tools/spikes/s11-dlssnr-proton/NOTES.md: the DLL's Vulkan exports, the parameter names it reads, and the layout of
// NGX's parameter object and Vulkan resource description.
#include "caller.h"

#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <map>
#include <string>

namespace {

constexpr unsigned kSuccess = 1, kFail = 0xBAD00000u;

// ---- NVSDK_NGX_Parameter ---------------------------------------------------------------------------------------
// The DLL calls the parameter object through an MSVC C++ vtable. MSVC groups overloads and lists each group in
// reverse order of declaration, so for NGX's class (Set x8, Get x8, Reset) the slots are:
//   0 Set(void*) 1 Set(D3D12*) 2 Set(D3D11*) 3 Set(int) 4 Set(uint) 5 Set(double) 6 Set(float) 7 Set(ull)
//   8 Get(void**) 9 Get(D3D12**) 10 Get(D3D11**) 11 Get(int*) 12 Get(uint*) 13 Get(double*) 14 Get(float*)
//   15 Get(ull*) 16 Reset()
// GCC orders vtables differently, so the table is built by hand from plain functions (on x64 Windows `this` is
// just the first argument).
struct Value {
    enum Type { Int, UInt, ULL, Float, Double, Ptr } type = UInt;
    union {
        int i;
        unsigned u;
        unsigned long long ull;
        float f;
        double d;
        void* p;
    };
    template <class T> T as() const
    {
        switch (type) {
        case Int: return T(i);
        case UInt: return T(u);
        case ULL: return T(ull);
        case Float: return T(f);
        case Double: return T(d);
        case Ptr: return T(reinterpret_cast<unsigned long long>(p));
        }
        return T();
    }
};

using Fn = void*;
struct Params {
    const Fn* vtable;
    std::map<std::string, Value> values;

    Value& slot(const char* n, Value::Type t)
    {
        Value& v = values[n];
        v.type = t;
        return v;
    }
    void seti(const char* n, int x) { slot(n, Value::Int).i = x; }
    void setu(const char* n, unsigned x) { slot(n, Value::UInt).u = x; }
    void setf(const char* n, float x) { slot(n, Value::Float).f = x; }
    void setp(const char* n, const void* x) { slot(n, Value::Ptr).p = const_cast<void*>(x); }
    const Value* find(const char* n) const
    {
        auto it = values.find(n);
        return it == values.end() ? nullptr : &it->second;
    }
};

void set_ptr(Params* s, const char* n, void* v) { s->setp(n, v); }
void set_int(Params* s, const char* n, int v) { s->seti(n, v); }
void set_uint(Params* s, const char* n, unsigned v) { s->setu(n, v); }
void set_double(Params* s, const char* n, double v) { s->slot(n, Value::Double).d = v; }
void set_float(Params* s, const char* n, float v) { s->setf(n, v); }
void set_ull(Params* s, const char* n, unsigned long long v) { s->slot(n, Value::ULL).ull = v; }
unsigned get_ptr(const Params* s, const char* n, void** out)
{
    const Value* v = s->find(n);
    if (!v || !out) return kFail;
    *out = v->type == Value::Ptr ? v->p : reinterpret_cast<void*>(v->as<unsigned long long>());
    return kSuccess;
}
template <class T> unsigned get(const Params* s, const char* n, T* out)
{
    const Value* v = s->find(n);
    if (!v || !out) return kFail;
    *out = v->as<T>();
    return kSuccess;
}
unsigned get_int(const Params* s, const char* n, int* o) { return get(s, n, o); }
unsigned get_uint(const Params* s, const char* n, unsigned* o) { return get(s, n, o); }
unsigned get_double(const Params* s, const char* n, double* o) { return get(s, n, o); }
unsigned get_float(const Params* s, const char* n, float* o) { return get(s, n, o); }
unsigned get_ull(const Params* s, const char* n, unsigned long long* o) { return get(s, n, o); }
void reset_params(Params* s) { s->values.clear(); }

const Fn kVtable[17] = {
    Fn(&set_ptr),  Fn(&set_ptr),    Fn(&set_ptr),   Fn(&set_int),    Fn(&set_uint),    Fn(&set_double),
    Fn(&set_float), Fn(&set_ull),   Fn(&get_ptr),   Fn(&get_ptr),    Fn(&get_ptr),     Fn(&get_int),
    Fn(&get_uint), Fn(&get_double), Fn(&get_float), Fn(&get_ull),    Fn(&reset_params),
};

// NVSDK_NGX_Resource_VK: union { ImageViewInfo {view, image, range, format, width, height}; BufferInfo } + type +
// read/write flag.
struct ResourceVK {
    VkImageView view;
    VkImage image;
    VkImageSubresourceRange range;
    VkFormat format;
    unsigned width, height;
    int type;  // 0 = image view
    bool read_write;
};
static_assert(offsetof(ResourceVK, type) == 48 && sizeof(ResourceVK) == 56);

void describe(ResourceVK& r, const CallerImage& im, bool rw)
{
    r = {};
    r.view = im.view;
    r.image = im.image;
    r.range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    r.format = im.format;
    r.width = im.width;
    r.height = im.height;
    r.read_write = rw;
}

// ---- nvngx_dlssnr.dll -------------------------------------------------------------------------------------------
using InitExtFn = unsigned (*)(unsigned long long app_id, const wchar_t* data_path, VkInstance, VkPhysicalDevice,
                               VkDevice, unsigned sdk_version, const void* feature_info);
using CreateFn = unsigned (*)(VkCommandBuffer, int feature, Params*, void** handle);
using EvaluateFn = unsigned (*)(VkCommandBuffer, const void* handle, const Params*, void* progress);
using ReleaseFn = unsigned (*)(void* handle);
using ShutdownFn = unsigned (*)(VkDevice);

constexpr unsigned long long kAppId = 0x0876232Cull;  // the application id DLSS NR integrations use
constexpr int kFeatureNR = 18;
constexpr unsigned kApiVersions[] = {0x15, 0x14, 0x13};

HMODULE g_dll;
InitExtFn g_init;
CreateFn g_create;
EvaluateFn g_evaluate;
ReleaseFn g_release;
ShutdownFn g_shutdown;
Params g_params[CALLER_MAX_FEATURES] = {{kVtable, {}}, {kVtable, {}}, {kVtable, {}}, {kVtable, {}}};
void* g_feature[CALLER_MAX_FEATURES];
ResourceVK g_res[CALLER_MAX_FEATURES][3];  // must stay valid while the DLL may read them
std::string g_error;

template <class T> T proc(const char* name) { return reinterpret_cast<T>(reinterpret_cast<void*>(GetProcAddress(g_dll, name))); }

void set_error(const char* what)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s (Windows error %lu)", what, GetLastError());
    g_error = buf;
}

} // namespace

extern "C" {

__declspec(dllexport) const char* caller_error() { return g_error.c_str(); }

__declspec(dllexport) unsigned caller_load(const wchar_t* path)
{
    g_dll = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_dll) return set_error("cannot load nvngx_dlssnr.dll"), 0;
    g_init = proc<InitExtFn>("NVSDK_NGX_VULKAN_Init_Ext");
    g_create = proc<CreateFn>("NVSDK_NGX_VULKAN_CreateFeature");
    g_evaluate = proc<EvaluateFn>("NVSDK_NGX_VULKAN_EvaluateFeature");
    g_release = proc<ReleaseFn>("NVSDK_NGX_VULKAN_ReleaseFeature");
    g_shutdown = proc<ShutdownFn>("NVSDK_NGX_VULKAN_Shutdown1");
    if (!g_init || !g_create || !g_evaluate || !g_release || !g_shutdown)
        return set_error("nvngx_dlssnr.dll has no Vulkan functions"), 0;
    return kSuccess;
}

__declspec(dllexport) unsigned caller_init(const wchar_t* data_dir, VkInstance inst, VkPhysicalDevice pd, VkDevice dev)
{
    unsigned r = kFail;
    for (unsigned v : kApiVersions)
        if ((r = g_init(kAppId, data_dir, inst, pd, dev, v, nullptr)) == kSuccess) break;
    return r;
}

__declspec(dllexport) unsigned caller_create(VkCommandBuffer cb, unsigned slot, unsigned w, unsigned h, const CallerTuning* t)
{
    if (slot >= CALLER_MAX_FEATURES) return kFail;
    Params& p = g_params[slot];
    p.setu("DLSSNR.Width", w);
    p.setu("DLSSNR.Height", h);
    p.setf("DLSSNR.ScalingRatio", 1.0f);
    p.setu("CreationNodeMask", 1);
    p.setu("VisibilityNodeMask", 1);
    p.seti("DLSSNR.Hint.Render.Preset", 0);
    p.setu("DLSSNR.Style", t->style);
    p.setf("DLSSNR.Intensity", t->intensity);
    p.setf("DLSSNR.LocalToneStrength", t->local_tone);
    p.setf("DLSSNR.LocalStructureStrength", t->local_structure);
    p.setf("DLSSNR.SkinStructureStrength", t->skin_structure);
    p.seti("DLSSNR.UseAutoMask", 1);
    return g_create(cb, kFeatureNR, &p, &g_feature[slot]);
}

__declspec(dllexport) unsigned caller_evaluate(VkCommandBuffer cb, unsigned slot, const CallerEval* e)
{
    if (slot >= CALLER_MAX_FEATURES || !g_feature[slot]) return kFail;
    Params& p = g_params[slot];
    ResourceVK* res = g_res[slot];
    describe(res[0], e->color, false);
    describe(res[1], e->output, true);
    const bool mv = e->motion.image != VK_NULL_HANDLE;
    if (mv) describe(res[2], e->motion, false);
    p.setp("DLSSNR.Color", &res[0]);
    p.setp("DLSSNR.Output", &res[1]);
    p.setp("DLSSNR.MVec", mv ? &res[2] : nullptr);
    p.setp("DLSSNR.Depth", nullptr);
    const unsigned w = e->color.width, h = e->color.height;
    for (const char* r : {"Color", "Output", "MVec"}) {
        char n[64];
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectBaseX", r), p.seti(n, 0);
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectBaseY", r), p.seti(n, 0);
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectWidth", r), p.seti(n, int(w));
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectHeight", r), p.seti(n, int(h));
    }
    p.setf("DLSSNR.MVecScaleX", 1.0f);  // pixels, current -> previous (as for DLSS SR, F1)
    p.setf("DLSSNR.MVecScaleY", 1.0f);
    p.seti("DLSSNR.DepthInverted", 1);
    p.seti("DLSSNR.Enabled", 1);
    p.seti("DLSSNR.Reset", int(e->reset));
    p.seti("DLSSNR.UICorrection", 0);
    return g_evaluate(cb, g_feature[slot], &p, nullptr);
}

__declspec(dllexport) unsigned caller_release(unsigned slot)
{
    unsigned r = kSuccess;
    for (unsigned i = 0; i < CALLER_MAX_FEATURES; ++i) {
        if ((slot < CALLER_MAX_FEATURES && i != slot) || !g_feature[i]) continue;
        if (unsigned ri = g_release(g_feature[i]); ri != kSuccess) r = ri;
        g_feature[i] = nullptr;
    }
    return r;
}

__declspec(dllexport) unsigned caller_shutdown(VkDevice dev) { return g_shutdown ? g_shutdown(dev) : kSuccess; }

} // extern "C"
