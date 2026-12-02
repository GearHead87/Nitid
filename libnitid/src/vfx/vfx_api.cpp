#include "vfx/vfx_api.hpp"

#include "core/check.hpp"
#include "core/log.hpp"
#include "core/runtime_search.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <vector>

#ifndef NITID_VFX_DEFAULT_DIR
#define NITID_VFX_DEFAULT_DIR ""
#endif

namespace nitid::vfx {

namespace fs = std::filesystem;
using runtime_search::Place;

namespace {

// Same order as NVIDIA's Python loader (nvvfx/_lib_loader.py): dependencies first, all RTLD_GLOBAL so the
// effect libraries that libVideoFX opens later resolve against them.
constexpr const char* kPreload[] = {
    "libnppc.so.12",   "libnppial.so.12", "libnppicc.so.12",   "libnppidei.so.12", "libnppif.so.12",
    "libnppig.so.12",  "libnppim.so.12",  "libnppist.so.12",   "libnppitc.so.12",  "libcudnn.so.9",
    "libNVCVImage.so", "libnvngxruntime.so", "libVideoFXLocal.so", "libVideoFX.so",
};

// nitid-setup-vfx unpacks NVIDIA's nvidia-vfx wheel into <root>/nitid/vfx and keeps the wheel's layout: the
// libraries in nvvfx/libs find the CUDA runtime through their RPATH ($ORIGIN/../../nvidia_vfx.libs).
constexpr const char* kWheelLibs = "nitid/vfx/nvvfx/libs";

// Per-user install: $XDG_DATA_HOME (default ~/.local/share)/nitid/vfx.
std::string user_data_dir()
{
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x) return (fs::path(x) / kWheelLibs).string();
    if (const char* h = std::getenv("HOME"); h && *h) return (fs::path(h) / ".local/share" / kWheelLibs).string();
    return {};
}

// System-wide install next to libnitid: <libdir>/nitid/vfx (e.g. /usr/lib/nitid/vfx, or a tarball's lib/).
std::string next_to_library_dir()
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void*>(&user_data_dir), &info) || !info.dli_fname) return {};
    std::error_code ec;
    auto lib = fs::canonical(info.dli_fname, ec);
    if (ec) return {};
    return (lib.parent_path() / kWheelLibs).string();
}

// Where to look, best first. A folder chosen explicitly (EngineOptions::vfx_runtime_dir, else $NITID_VFX_DIR) replaces
// the search: only that folder, so a test or a user can pick one copy (or hide them all).
std::vector<Place> candidate_dirs(const std::string& explicit_dir)
{
    if (!explicit_dir.empty()) return {{explicit_dir, "chosen by the app"}};
    if (const char* e = std::getenv("NITID_VFX_DIR"); e && *e) return {{e, "set by NITID_VFX_DIR"}};
    std::vector<Place> dirs;
    runtime_search::add(dirs, user_data_dir(), "your user's copy, from nitid-setup-vfx");
    const std::string next = next_to_library_dir();
    runtime_search::add(dirs, next, runtime_search::why_next_to_nitid(next));
    // A distro package's (AUR: nitid-vfx-runtime), also for a Nitid installed elsewhere (nitid-bin: /opt/nitid)
    runtime_search::add(dirs, std::string("/usr/lib/") + kWheelLibs, "installed for all users");
    if (*NITID_VFX_DEFAULT_DIR) runtime_search::add(dirs, NITID_VFX_DEFAULT_DIR, "developer build");
    return dirs;
}

// Why no runtime was found, and what to do about it.
std::string not_found(const std::vector<Place>& dirs)
{
    if (dirs.size() == 1 && dirs[0].why.starts_with("set by"))
        return "libVideoFX.so not found in " + runtime_search::pretty(dirs[0].dir) + " (" + dirs[0].why +
               "; unset it to search the usual places)";
    if (dirs.size() == 1 && dirs[0].why == "chosen by the app")
        return "libVideoFX.so not found in " + runtime_search::pretty(dirs[0].dir) + " (" + dirs[0].why + ")";
    return "NVIDIA's VFX runtime is not installed: install nitid-vfx-runtime (Arch Linux: AUR) or run "
           "nitid-setup-vfx. Searched: " + runtime_search::list(dirs);
}

template <class F> bool sym(F& f, const char* name)
{
    f = reinterpret_cast<F>(dlsym(RTLD_DEFAULT, name));
    return f != nullptr;
}

} // namespace

void Api::check(NvCV_Status s, const char* what) const
{
    if (s != NVCV_SUCCESS) failf("VFX: {} failed ({} {})", what, int(s), ErrorString ? ErrorString(s) : "");
}

std::shared_ptr<const Api> load_api(const std::string& explicit_dir, std::string* error)
{
    // Loading is process-wide; do it once.
    static std::shared_ptr<const Api> cached;
    static std::string cached_error;
    static bool tried = false;
    if (tried) {
        if (error) *error = cached_error;
        return cached;
    }
    tried = true;

    const auto places = candidate_dirs(explicit_dir);
    cached_error = not_found(places);
    for (const auto& place : places) {
        const std::string& d = place.dir;
        if (!fs::exists(fs::path(d) / "libVideoFX.so")) continue;
        bool core_ok = true;
        for (const char* lib : kPreload) {
            auto p = fs::path(d) / lib;
            if (!fs::exists(p)) continue;  // optional ones differ between releases
            if (!dlopen(p.c_str(), RTLD_NOW | RTLD_GLOBAL)) {
                cached_error = std::string("cannot load ") + lib + ": " + dlerror();
                core_ok = false;
                break;
            }
        }
        if (!core_ok) continue;
        // Effect libraries (libnvVFX*.so) and their NGX models (libnvidia-ngx-*.so.<version>): libVideoFX
        // opens them by name, which only works if they are already loaded.
        for (const auto& ent : fs::directory_iterator(d)) {
            std::string name = ent.path().filename().string();
            if (name.starts_with("libnvVFX") || name.starts_with("libnvidia-ngx-")) {
                if (!dlopen(ent.path().c_str(), RTLD_NOW | RTLD_GLOBAL))
                    log::warn("cannot load {}: {}", name, dlerror());
            }
        }

        auto api = std::make_shared<Api>();
        bool ok = sym(api->GetVersion, "NvVFX_GetVersion") && sym(api->CreateEffect, "NvVFX_CreateEffect") &&
                  sym(api->DestroyEffect, "NvVFX_DestroyEffect") && sym(api->SetU32, "NvVFX_SetU32") &&
                  sym(api->SetF32, "NvVFX_SetF32") && sym(api->SetImage, "NvVFX_SetImage") &&
                  sym(api->SetCudaStream, "NvVFX_SetCudaStream") && sym(api->Load, "NvVFX_Load") &&
                  sym(api->Run, "NvVFX_Run") && sym(api->ImageInit, "NvCVImage_Init") &&
                  sym(api->ErrorString, "NvCV_GetErrorStringFromCode");
        if (!ok) {
            cached_error = "VFX runtime in " + d + " is missing expected functions";
            continue;
        }
        unsigned v = 0;
        api->GetVersion(&v);
        api->version = std::to_string(v >> 24) + "." + std::to_string((v >> 16) & 0xff) + "." +
                       std::to_string((v >> 8) & 0xff) + "." + std::to_string(v & 0xff);
        api->dir = d;
        api->found_by = place.why;
        log::info("VFX runtime {} loaded from {} ({})", api->version, d, place.why);
        cached = api;
        cached_error.clear();
        break;
    }
    if (!cached) log::warn("AI effects unavailable: {}", cached_error);
    if (error) *error = cached_error;
    return cached;
}

NvCVImage rgba_image(const Api& api, void* gpu_ptr, unsigned width, unsigned height)
{
    NvCVImage img{};
    api.check(api.ImageInit(&img, width, height, int(width * 4), gpu_ptr, NVCV_RGBA, NVCV_U8, NVCV_CHUNKY, NVCV_GPU),
              "NvCVImage_Init");
    return img;
}

} // namespace nitid::vfx

// nvCVImage.h's C++ NvCVImage class calls NvCVImage_Alloc / NvCVImage_Dealloc from its constructor and
// destructor. libnitid doesn't link the runtime (it's dlopen'ed), so forward those two calls to it.
// These definitions have hidden visibility, so RTLD_DEFAULT finds the runtime's real functions.
extern "C" {

NvCV_Status NvCV_API NvCVImage_Alloc(NvCVImage* im, unsigned width, unsigned height, NvCVImage_PixelFormat format,
                                     NvCVImage_ComponentType type, unsigned layout, unsigned mem_space, unsigned alignment)
{
    using Fn = NvCV_Status (*)(NvCVImage*, unsigned, unsigned, NvCVImage_PixelFormat, NvCVImage_ComponentType, unsigned,
                               unsigned, unsigned);
    static Fn fn = nullptr;
    if (!fn) fn = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, "NvCVImage_Alloc"));
    if (fn) return fn(im, width, height, format, type, layout, mem_space, alignment);
    // Runtime not loaded: leave an empty image (plain data; no constructor call, which would recurse).
    std::memset(static_cast<void*>(im), 0, sizeof(NvCVImage));
    return width || height ? NVCV_ERR_LIBRARY : NVCV_SUCCESS;
}

void NvCV_API NvCVImage_Dealloc(NvCVImage* im)
{
    using Fn = void (*)(NvCVImage*);
    static Fn fn = nullptr;
    if (!fn) fn = reinterpret_cast<Fn>(dlsym(RTLD_DEFAULT, "NvCVImage_Dealloc"));
    if (fn) fn(im);
}

} // extern "C"
