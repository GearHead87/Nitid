// S11: the caller module, built as "nvngx.dll". Loads nvngx_dlssnr.dll and makes every call into it, so the
// DLL's caller check sees a module named nvngx.dll. Our own code, written from the facts in NOTES.md (exported
// function signatures, parameter names), not copied from other projects.
#include "shim.h"

#include <windows.h>

#include <cstddef>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <map>
#include <set>
#include <string>

namespace {

// ---- NVSDK_NGX_Parameter -------------------------------------------------------------------------------------
// The DLL reads parameters through a C++ object built by MSVC. MSVC lays out overloaded virtual functions grouped
// and in reverse order of declaration (nvsdk_ngx_params.h declares Set(ull, float, double, uint, int, D3D11,
// D3D12, void*), then the same Gets, then Reset), so the table is:
//   0 Set(void*)  1 Set(D3D12*)  2 Set(D3D11*)  3 Set(int)  4 Set(uint)  5 Set(double)  6 Set(float)  7 Set(ull)
//   8 Get(void**) 9 Get(D3D12**) 10 Get(D3D11**) 11 Get(int*) 12 Get(uint*) 13 Get(double*) 14 Get(float*)
//   15 Get(ull*)  16 Reset()
// We build that table by hand (MinGW's C++ ABI orders vtables differently). On x64 Windows `this` is simply the
// first argument, so plain functions work.
constexpr unsigned kSuccess = 1, kFail = 0xBAD00000u;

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
    template <class T> T num() const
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

struct Params;
using Fn = void*;
struct Params {
    const Fn* vtable;
    std::map<std::string, Value> values;
    std::set<std::string> log;  // "name (type)" for every name the DLL asked for, '!' = not set by us

    void seti(const char* n, int v) { auto& x = values[n]; x.type = Value::Int; x.i = v; }
    void setu(const char* n, unsigned v) { auto& x = values[n]; x.type = Value::UInt; x.u = v; }
    void setull(const char* n, unsigned long long v) { auto& x = values[n]; x.type = Value::ULL; x.ull = v; }
    void setf(const char* n, float v) { auto& x = values[n]; x.type = Value::Float; x.f = v; }
    void setp(const char* n, const void* v) { auto& x = values[n]; x.type = Value::Ptr; x.p = const_cast<void*>(v); }

    const Value* find(const char* n, const char* type)
    {
        auto it = values.find(n);
        log.insert(std::string(n) + " (" + type + ")" + (it == values.end() ? " !" : ""));
        return it == values.end() ? nullptr : &it->second;
    }
};

void p_set_ptr(Params* s, const char* n, void* v) { s->setp(n, v); }
void p_set_int(Params* s, const char* n, int v) { s->seti(n, v); }
void p_set_uint(Params* s, const char* n, unsigned v) { s->setu(n, v); }
void p_set_double(Params* s, const char* n, double v) { auto& x = s->values[n]; x.type = Value::Double; x.d = v; }
void p_set_float(Params* s, const char* n, float v) { s->setf(n, v); }
void p_set_ull(Params* s, const char* n, unsigned long long v) { s->setull(n, v); }

unsigned p_get_ptr(Params* s, const char* n, void** out)
{
    const Value* v = s->find(n, "ptr");
    if (!v || !out) return kFail;
    *out = v->type == Value::Ptr ? v->p : reinterpret_cast<void*>(v->num<unsigned long long>());
    return kSuccess;
}
template <class T> unsigned p_get(Params* s, const char* n, T* out, const char* type)
{
    const Value* v = s->find(n, type);
    if (!v || !out) return kFail;
    *out = v->num<T>();
    return kSuccess;
}
unsigned p_get_int(Params* s, const char* n, int* o) { return p_get(s, n, o, "int"); }
unsigned p_get_uint(Params* s, const char* n, unsigned* o) { return p_get(s, n, o, "uint"); }
unsigned p_get_double(Params* s, const char* n, double* o) { return p_get(s, n, o, "double"); }
unsigned p_get_float(Params* s, const char* n, float* o) { return p_get(s, n, o, "float"); }
unsigned p_get_ull(Params* s, const char* n, unsigned long long* o) { return p_get(s, n, o, "ull"); }
void p_reset(Params* s) { s->values.clear(); }

const Fn kVtable[17] = {
    Fn(&p_set_ptr), Fn(&p_set_ptr), Fn(&p_set_ptr), Fn(&p_set_int), Fn(&p_set_uint), Fn(&p_set_double),
    Fn(&p_set_float), Fn(&p_set_ull), Fn(&p_get_ptr), Fn(&p_get_ptr), Fn(&p_get_ptr), Fn(&p_get_int),
    Fn(&p_get_uint), Fn(&p_get_double), Fn(&p_get_float), Fn(&p_get_ull), Fn(&p_reset),
};

// ---- the DLL's exports (signatures: NOTES.md) --------------------------------------------------------------
using InitExtFn = unsigned (*)(unsigned long long app_id, const wchar_t* data_path, VkInstance, VkPhysicalDevice,
                               VkDevice, unsigned sdk_version, const void* feature_info);
using CreateFn = unsigned (*)(VkCommandBuffer, int feature, Params*, void** handle);
using EvaluateFn = unsigned (*)(VkCommandBuffer, const void* handle, const Params*, void* progress_callback);
using ReleaseFn = unsigned (*)(void* handle);
using ShutdownFn = unsigned (*)(VkDevice);

constexpr unsigned long long kAppId = 0x0876232Cull;  // the application ID NR's own integrations use
constexpr int kFeatureNR = 18;

HMODULE g_dll;
InitExtFn g_init;
CreateFn g_create;
EvaluateFn g_evaluate;
ReleaseFn g_release;
ShutdownFn g_shutdown;
Params g_params{kVtable, {}, {}};
void* g_feature;
std::string g_error, g_log;

// The resource descriptions must stay alive while the DLL may read them.
struct ResourceVK {
    VkImageView view;
    VkImage image;
    VkImageSubresourceRange range;
    VkFormat format;
    unsigned width, height;  // (the union's other member, {VkBuffer, uint}, is smaller)
    int type;                // 0 = image view
    bool read_write;
};
ResourceVK g_res[3];

void describe(ResourceVK& r, const ShimImage& im, bool rw)
{
    r = {};
    r.view = im.view;
    r.image = im.image;
    r.range = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    r.format = im.format;
    r.width = im.width;
    r.height = im.height;
    r.type = 0;
    r.read_write = rw;
}

void fail(const char* what)
{
    char buf[256];
    std::snprintf(buf, sizeof buf, "%s (Windows error %lu)", what, GetLastError());
    g_error = buf;
}

// ---- diagnostics: watch (and optionally answer) the DLL's "who called me" questions -------------------------
// S11_TRACE=1 logs the DLL's GetModuleFileName / GetModuleHandle calls; S11_NAME=1 additionally answers
// GetModuleFileNameW for this module with the bare name "nvngx.dll" instead of its full path.
std::string g_trace;
HMODULE g_self;
bool g_bare_name;
decltype(&GetModuleFileNameW) real_GetModuleFileNameW = &GetModuleFileNameW;
decltype(&GetModuleFileNameA) real_GetModuleFileNameA = &GetModuleFileNameA;
decltype(&GetModuleHandleExW) real_GetModuleHandleExW = &GetModuleHandleExW;
decltype(&GetModuleHandleExA) real_GetModuleHandleExA = &GetModuleHandleExA;
decltype(&GetModuleHandleW) real_GetModuleHandleW = &GetModuleHandleW;
decltype(&GetProcAddress) real_GetProcAddress = &GetProcAddress;
decltype(&LoadLibraryW) real_LoadLibraryW = &LoadLibraryW;
decltype(&LoadLibraryExW) real_LoadLibraryExW = &LoadLibraryExW;
decltype(&GetModuleHandleA) real_GetModuleHandleA = &GetModuleHandleA;
decltype(&OutputDebugStringA) real_OutputDebugStringA = &OutputDebugStringA;

void trace(const char* fmt, auto... a)
{
    char buf[600];
    std::snprintf(buf, sizeof buf, fmt, a...);
    if (g_trace.size() < 20000) g_trace += std::string(buf) + "\n";
}
std::string narrow(const wchar_t* w)
{
    std::string s;
    for (; w && *w; ++w) s += char(*w < 128 ? *w : '?');
    return s;
}
const char* who(HMODULE m)
{
    static char buf[MAX_PATH];
    if (!m) return "(exe)";
    if (m == g_self) return "(shim)";
    if (!real_GetModuleFileNameA(m, buf, MAX_PATH)) return "?";
    const char* b = std::strrchr(buf, '\\');
    return b ? b + 1 : buf;
}

DWORD WINAPI hook_GetModuleFileNameW(HMODULE m, LPWSTR out, DWORD size)
{
    if (g_bare_name && m == g_self && out && size > 9) {
        std::memcpy(out, L"nvngx.dll", 10 * sizeof(wchar_t));
        trace("GetModuleFileNameW(%s) -> nvngx.dll (bare name)", who(m));
        return 9;
    }
    DWORD r = real_GetModuleFileNameW(m, out, size);
    trace("GetModuleFileNameW(%s) -> %s", who(m), r ? narrow(out).c_str() : "0");
    return r;
}
DWORD WINAPI hook_GetModuleFileNameA(HMODULE m, LPSTR out, DWORD size)
{
    DWORD r = real_GetModuleFileNameA(m, out, size);
    trace("GetModuleFileNameA(%s) -> %s", who(m), r ? out : "0");
    return r;
}
BOOL WINAPI hook_GetModuleHandleExW(DWORD flags, LPCWSTR name, HMODULE* out)
{
    BOOL r = real_GetModuleHandleExW(flags, name, out);
    trace("GetModuleHandleExW(flags %lx, %s) -> %s", flags,
          (flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) ? "address" : narrow(name).c_str(), r && out ? who(*out) : "fail");
    return r;
}
BOOL WINAPI hook_GetModuleHandleExA(DWORD flags, LPCSTR name, HMODULE* out)
{
    BOOL r = real_GetModuleHandleExA(flags, name, out);
    trace("GetModuleHandleExA(flags %lx, %s) -> %s", flags,
          (flags & GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS) ? "address" : (name ? name : "null"), r && out ? who(*out) : "fail");
    return r;
}
HMODULE WINAPI hook_GetModuleHandleW(LPCWSTR name)
{
    HMODULE r = real_GetModuleHandleW(name);
    trace("GetModuleHandleW(%s) -> %s", name ? narrow(name).c_str() : "null", r ? who(r) : "null");
    return r;
}

FARPROC WINAPI hook_GetProcAddress(HMODULE m, LPCSTR name)
{
    FARPROC r = real_GetProcAddress(m, name);
    const bool ordinal = reinterpret_cast<ULONG_PTR>(name) < 0x10000;
    char num[16];
    std::snprintf(num, sizeof num, "#%u", unsigned(reinterpret_cast<ULONG_PTR>(name)));
    trace("GetProcAddress(%s, %s) -> %s", who(m), ordinal ? num : name, r ? "ok" : "NULL");
    return r;
}
HMODULE WINAPI hook_LoadLibraryW(LPCWSTR name)
{
    HMODULE r = real_LoadLibraryW(name);
    trace("LoadLibraryW(%s) -> %s", narrow(name).c_str(), r ? who(r) : "NULL");
    return r;
}
HMODULE WINAPI hook_LoadLibraryExW(LPCWSTR name, HANDLE f, DWORD flags)
{
    HMODULE r = real_LoadLibraryExW(name, f, flags);
    trace("LoadLibraryExW(%s, %lx) -> %s", narrow(name).c_str(), flags, r ? who(r) : "NULL");
    return r;
}
HMODULE WINAPI hook_GetModuleHandleA(LPCSTR name)
{
    HMODULE r = real_GetModuleHandleA(name);
    trace("GetModuleHandleA(%s) -> %s", name ? name : "null", r ? who(r) : "null");
    return r;
}

void WINAPI hook_OutputDebugStringA(LPCSTR s) { if (s) trace("DBG: %s", s); }

// Points the DLL's import of `fn` (from KERNEL32) at `hook`.
bool patch_import(HMODULE mod, const char* fn, void* hook)
{
    auto* base = reinterpret_cast<unsigned char*>(mod);
    auto* nt = reinterpret_cast<IMAGE_NT_HEADERS64*>(base + reinterpret_cast<IMAGE_DOS_HEADER*>(base)->e_lfanew);
    auto& dir = nt->OptionalHeader.DataDirectory[IMAGE_DIRECTORY_ENTRY_IMPORT];
    for (auto* d = reinterpret_cast<IMAGE_IMPORT_DESCRIPTOR*>(base + dir.VirtualAddress); d->Name; ++d) {
        if (_stricmp(reinterpret_cast<char*>(base + d->Name), "KERNEL32.dll")) continue;
        auto* names = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->OriginalFirstThunk);
        auto* slots = reinterpret_cast<IMAGE_THUNK_DATA64*>(base + d->FirstThunk);
        for (; names->u1.AddressOfData; ++names, ++slots) {
            if (IMAGE_SNAP_BY_ORDINAL64(names->u1.Ordinal)) continue;
            auto* ibn = reinterpret_cast<IMAGE_IMPORT_BY_NAME*>(base + names->u1.AddressOfData);
            if (std::strcmp(reinterpret_cast<char*>(ibn->Name), fn)) continue;
            DWORD old;
            VirtualProtect(&slots->u1.Function, 8, PAGE_READWRITE, &old);
            slots->u1.Function = reinterpret_cast<ULONGLONG>(hook);
            VirtualProtect(&slots->u1.Function, 8, old, &old);
            return true;
        }
    }
    return false;
}

void install_hooks()
{
    const char* t = std::getenv("S11_TRACE");
    const char* n = std::getenv("S11_NAME");
    g_bare_name = n && *n == '1';
    if (!(t && *t == '1') && !g_bare_name) return;
    GetModuleHandleExW(GET_MODULE_HANDLE_EX_FLAG_FROM_ADDRESS | GET_MODULE_HANDLE_EX_FLAG_UNCHANGED_REFCOUNT,
                       reinterpret_cast<LPCWSTR>(&install_hooks), &g_self);
    trace("hooks: GetModuleFileNameW %d, GetModuleFileNameA %d, GetModuleHandleExW %d, GetModuleHandleExA %d, "
          "GetModuleHandleW %d",
          patch_import(g_dll, "GetModuleFileNameW", reinterpret_cast<void*>(&hook_GetModuleFileNameW)),
          patch_import(g_dll, "GetModuleFileNameA", reinterpret_cast<void*>(&hook_GetModuleFileNameA)),
          patch_import(g_dll, "GetModuleHandleExW", reinterpret_cast<void*>(&hook_GetModuleHandleExW)),
          patch_import(g_dll, "GetModuleHandleExA", reinterpret_cast<void*>(&hook_GetModuleHandleExA)),
          patch_import(g_dll, "GetModuleHandleW", reinterpret_cast<void*>(&hook_GetModuleHandleW)));
    if (t && *t == '1') {
        patch_import(g_dll, "GetProcAddress", reinterpret_cast<void*>(&hook_GetProcAddress));
        patch_import(g_dll, "LoadLibraryW", reinterpret_cast<void*>(&hook_LoadLibraryW));
        patch_import(g_dll, "LoadLibraryExW", reinterpret_cast<void*>(&hook_LoadLibraryExW));
        patch_import(g_dll, "GetModuleHandleA", reinterpret_cast<void*>(&hook_GetModuleHandleA));
        patch_import(g_dll, "OutputDebugStringA", reinterpret_cast<void*>(&hook_OutputDebugStringA));
    }
}

} // namespace

// NVSDK_NGX_Resource_VK: union { ImageViewInfo {view, image, range, format, w, h}; BufferInfo } + type + bool.
static_assert(offsetof(ResourceVK, type) == 48 && sizeof(ResourceVK) == 56);

extern "C" {

__declspec(dllexport) const char* shim_error() { return g_error.c_str(); }
__declspec(dllexport) const char* shim_trace() { return g_trace.c_str(); }

__declspec(dllexport) const char* shim_param_log()
{
    g_log.clear();
    for (auto& s : g_params.log) g_log += s + "\n";
    return g_log.c_str();
}

__declspec(dllexport) unsigned shim_load(const wchar_t* path)
{
    g_dll = LoadLibraryExW(path, nullptr, LOAD_WITH_ALTERED_SEARCH_PATH);
    if (!g_dll) return fail("LoadLibrary nvngx_dlssnr.dll failed"), 0;
    g_init = reinterpret_cast<InitExtFn>(GetProcAddress(g_dll, "NVSDK_NGX_VULKAN_Init_Ext"));
    g_create = reinterpret_cast<CreateFn>(GetProcAddress(g_dll, "NVSDK_NGX_VULKAN_CreateFeature"));
    g_evaluate = reinterpret_cast<EvaluateFn>(GetProcAddress(g_dll, "NVSDK_NGX_VULKAN_EvaluateFeature"));
    g_release = reinterpret_cast<ReleaseFn>(GetProcAddress(g_dll, "NVSDK_NGX_VULKAN_ReleaseFeature"));
    g_shutdown = reinterpret_cast<ShutdownFn>(GetProcAddress(g_dll, "NVSDK_NGX_VULKAN_Shutdown1"));
    if (!g_init || !g_create || !g_evaluate || !g_release || !g_shutdown) return fail("Vulkan exports missing"), 0;
    install_hooks();
    return kSuccess;
}

__declspec(dllexport) unsigned shim_init(const wchar_t* data_dir, VkInstance inst, VkPhysicalDevice pd, VkDevice dev,
                                         unsigned version)
{
    return g_init(kAppId, data_dir, inst, pd, dev, version, nullptr);
}

__declspec(dllexport) unsigned shim_create(VkCommandBuffer cb, unsigned w, unsigned h, const ShimTuning* t)
{
    Params& p = g_params;
    for (const char* n : {"DLSSNR.Width", "DLSSNR.InputWidth", "DLSSNR.OutputWidth", "DLSSNR.Output.Width", "Width"})
        p.setu(n, w);
    for (const char* n : {"DLSSNR.Height", "DLSSNR.InputHeight", "DLSSNR.OutputHeight", "DLSSNR.Output.Height", "Height"})
        p.setu(n, h);
    p.setu("DLSSNR.Upscaling", 0);
    p.setf("DLSSNR.Scale", 1.0f);
    p.setf("DLSSNR.ScalingRatio", 1.0f);
    p.setu("PerfQualityValue", 1);  // balanced
    p.setu("CreationNodeMask", 1);
    p.setu("VisibilityNodeMask", 1);
    p.setu("Feature_Flags", 0x8);  // auto exposure
    p.setf("InPreExposure", 1.0f);
    p.setf("InExposureScale", 1.0f);
    p.setu("DLSSNR.Hint.Render.Preset", t->preset);
    p.setu("DLSSNR.Style", t->style);
    p.setf("DLSSNR.Intensity", t->intensity);
    p.setf("DLSSNR.LocalToneStrength", t->local_tone);
    p.setf("DLSSNR.LocalStructureStrength", t->local_structure);
    p.setf("DLSSNR.SkinStructureStrength", t->skin_structure);
    p.setu("DLSSNR.UseAutoMask", t->auto_mask);
    return g_create(cb, kFeatureNR, &p, &g_feature);
}

__declspec(dllexport) unsigned shim_evaluate(VkCommandBuffer cb, const ShimEval* e)
{
    Params& p = g_params;
    describe(g_res[0], e->color, false);
    describe(g_res[1], e->output, true);
    const bool mv = e->motion.image != VK_NULL_HANDLE;
    if (mv) describe(g_res[2], e->motion, false);
    p.setp("DLSSNR.Color", &g_res[0]);
    p.setp("DLSSNR.Output", &g_res[1]);
    p.setp("DLSSNR.MVec", mv ? &g_res[2] : nullptr);
    p.setp("DLSSNR.Depth", nullptr);
    const unsigned w = e->color.width, h = e->color.height;
    for (const char* r : {"Color", "Output", "MVec"}) {
        char n[64];
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectBaseX", r), p.setu(n, 0);
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectBaseY", r), p.setu(n, 0);
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectWidth", r), p.setu(n, w);
        std::snprintf(n, sizeof n, "DLSSNR.%sSubrectHeight", r), p.setu(n, h);
    }
    p.setf("DLSSNR.MVecScaleX", 1.0f);
    p.setf("DLSSNR.MVecScaleY", 1.0f);
    p.setu("DLSSNR.DepthInverted", 1);
    p.setu("DLSSNR.Enabled", 1);
    p.setu("DLSSNR.Reset", e->reset);
    p.setu("Reset", e->reset);
    p.setu("DLSSNR.UICorrection", 0);
    p.setf("Sharpness", e->sharpness);
    return g_evaluate(cb, g_feature, &p, nullptr);
}

__declspec(dllexport) unsigned shim_release()
{
    unsigned r = kSuccess;
    if (g_feature) r = g_release(g_feature);
    g_feature = nullptr;
    return r;
}

__declspec(dllexport) unsigned shim_shutdown(VkDevice dev) { return g_shutdown ? g_shutdown(dev) : kSuccess; }

} // extern "C"
