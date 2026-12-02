#include "dlss/runtime.hpp"

#include "core/log.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>

namespace nitid::dlss {

namespace fs = std::filesystem;

namespace {

// Folder of libnitid.so itself (the module and a system-wide runtime live next to it).
fs::path library_dir()
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void*>(&library_dir), &info) || !info.dli_fname) return {};
    return fs::path(info.dli_fname).parent_path();
}

void module_log(int level, const char* msg)
{
    if (level >= 2) log::error("{}", msg);
    else if (level == 1) log::warn("{}", msg);
    else log::info("{}", msg);
}

bool has_runtime(const fs::path& d)
{
    std::error_code ec;
    if (!fs::is_directory(d, ec)) return false;
    for (auto& e : fs::directory_iterator(d, ec))
        if (e.path().filename().string().starts_with("libnvidia-ngx-dlss")) return true;
    return false;
}

} // namespace

std::vector<runtime_search::Place> Runtime::search_places()
{
    std::vector<runtime_search::Place> places;
    if (const char* e = std::getenv("NITID_DLSS_DIR"); e && *e) return {{e, "set by NITID_DLSS_DIR"}};  // only there
    if (const char* x = std::getenv("XDG_DATA_HOME"); x && *x)
        runtime_search::add(places, (fs::path(x) / "nitid/dlss").string(), "your user's copy, from nitid-setup-dlss");
    else if (const char* h = std::getenv("HOME"); h && *h)
        runtime_search::add(places, (fs::path(h) / ".local/share/nitid/dlss").string(),
                            "your user's copy, from nitid-setup-dlss");
    if (auto lib = library_dir(); !lib.empty()) {
        const std::string next = (lib / "nitid/dlss").string();
        runtime_search::add(places, next, runtime_search::why_next_to_nitid(next));
    }
    // A distro package's (AUR: nitid-dlss-runtime), also for Nitid in /opt (nitid-bin)
    runtime_search::add(places, "/usr/lib/nitid/dlss", "installed for all users");
    if (*NITID_DLSS_DEFAULT_DIR) runtime_search::add(places, NITID_DLSS_DEFAULT_DIR, "developer build");  // the SDK's
    return places;
}

std::vector<runtime_search::Place> Runtime::runtime_dirs()
{
    std::vector<runtime_search::Place> found;
    for (auto& p : search_places())
        if (has_runtime(p.dir)) found.push_back(p);
    return found;
}

std::unique_ptr<Runtime> Runtime::load(std::string* why)
{
    std::vector<fs::path> candidates;
    if (const char* e = std::getenv("NITID_DLSS_MODULE"); e && *e) candidates.emplace_back(e);  // explicit: only it
    else if (auto lib = library_dir(); !lib.empty()) candidates.push_back(lib / "libnitid-dlss.so");
    void* h = nullptr;
    std::string err = "the DLSS module (libnitid-dlss.so) is not part of this build";
    for (auto& c : candidates) {
        std::error_code ec;
        if (!fs::exists(c, ec)) {
            err = c.string() + " not found";
            continue;
        }
        h = dlopen(c.c_str(), RTLD_NOW | RTLD_LOCAL);
        if (h) break;
        const char* e = dlerror();
        err = std::string("can't load ") + c.string() + ": " + (e ? e : "?");
    }
    if (!h) {
        if (why) *why = err;
        return nullptr;
    }
    auto get = reinterpret_cast<NitidDlssGetApi>(dlsym(h, NITID_DLSS_ENTRY));
    const NitidDlssApi* api = get ? get() : nullptr;
    if (!api || api->abi != NITID_DLSS_ABI) {
        if (why) *why = "the DLSS module does not match this libnitid (rebuild or reinstall Nitid)";
        dlclose(h);
        return nullptr;
    }
    std::unique_ptr<Runtime> r(new Runtime());
    r->lib_ = h;
    r->api_ = api;
    return r;
}

Runtime::~Runtime()
{
    if (started_) api_->shutdown();
    if (lib_) dlclose(lib_);
}

std::vector<std::string> Runtime::instance_extensions() const
{
    uint32_t n = 0;
    const char* const* e = api_->instance_extensions(&n);
    return {e, e + n};
}

std::vector<std::string> Runtime::device_extensions() const
{
    uint32_t n = 0;
    const char* const* e = api_->device_extensions(&n);
    return {e, e + n};
}

bool Runtime::start(gpu::VulkanContext& vk, std::string* why)
{
    if (started_) return true;
    if (!vk.optional_extensions) {
        if (why) *why = "the GPU / driver lacks Vulkan extensions DLSS needs";
        return false;
    }
    if (!vk.work_queue) {
        if (why) *why = "not enough Vulkan queues";
        return false;
    }
    const auto dirs = runtime_dirs();
    if (dirs.empty()) {
        const auto searched = search_places();
        if (why) {
            if (searched.size() == 1 && searched[0].why.starts_with("set by"))
                *why = "NVIDIA's DLSS runtime is not in " + runtime_search::pretty(searched[0].dir) + " (" +
                       searched[0].why + "; unset it to search the usual places)";
            else
                *why = "NVIDIA's DLSS runtime is not installed: install nitid-dlss-runtime (Arch Linux: AUR) or run "
                       "nitid-setup-dlss. Searched: " + runtime_search::list(searched);
        }
        return false;
    }
    std::vector<const char*> ptrs;
    for (auto& d : dirs) ptrs.push_back(d.dir.c_str());
    fs::path data;
    if (const char* x = std::getenv("XDG_CACHE_HOME"); x && *x) data = fs::path(x) / "nitid/ngx";
    else if (const char* h = std::getenv("HOME"); h && *h) data = fs::path(h) / ".cache/nitid/ngx";
    else data = fs::temp_directory_path() / "nitid-ngx";
    std::error_code ec;
    fs::create_directories(data, ec);

    NitidDlssInitInfo info{};
    info.instance = vk.instance;
    info.phys = vk.phys;
    info.device = vk.device;
    info.get_instance_proc = vkGetInstanceProcAddr;
    info.get_device_proc = vkGetDeviceProcAddr;
    info.runtime_dirs = ptrs.data();
    info.runtime_dir_count = uint32_t(ptrs.size());
    const std::string data_s = data.string();
    info.data_dir = data_s.c_str();
    info.app_version = NITID_VERSION_STRING;
    info.log = module_log;
    char err[512] = {};
    if (!api_->init(&info, &caps_, err, sizeof err)) {
        if (why) *why = err;
        return false;
    }
    started_ = true;
    dir_ = dirs.front().dir;
    found_by_ = dirs.front().why;
    log::info("DLSS {} from {} ({})", sdk_version(), dir_, found_by_);
    return true;
}

} // namespace nitid::dlss
