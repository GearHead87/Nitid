#include "dlss5/client.hpp"

#include "../../dlss5-helper/protocol.h"
#include "core/log.hpp"

#include <fcntl.h>
#include <sched.h>
#include <signal.h>
#include <spawn.h>
#include <sys/mman.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <vector>

extern char** environ;

namespace nitid::dlss5 {

namespace fs = std::filesystem;
using Clock = std::chrono::steady_clock;

namespace {

std::string winpath(const std::string& p)
{
    std::string w = "Z:" + p;
    for (char& c : w)
        if (c == '/') c = '\\';
    return w;
}

double ms_since(Clock::time_point t) { return std::chrono::duration<double, std::milli>(Clock::now() - t).count(); }

constexpr double kStartTimeoutMs = 120'000;  // the first start creates a Proton prefix
constexpr double kFrameTimeoutMs = 3'000;

} // namespace

Client::Client(gpu::CudaContext& cuda, Setup setup) : cuda_(cuda), setup_(std::move(setup)) {}

Client::~Client() { stop(); }

std::string Client::note() const
{
    std::lock_guard lk(mu_);
    return note_;
}

void Client::fail(std::string why)
{
    log::error("DLSS 5: {}", why);
    {
        std::lock_guard lk(mu_);
        note_ = std::move(why);
    }
    state_ = State::Failed;
}

void Client::start(uint32_t max_w, uint32_t max_h)
{
    max_w_ = max_w, max_h_ = max_h;
    state_ = State::Starting;
    {
        std::lock_guard lk(mu_);
        note_ = "starting (Proton " + setup_.proton.name + ")";
    }
    thread_ = std::thread([this] { launch(); });
}

void Client::launch()
{
    const auto t0 = Clock::now();
    // ---- shared file -------------------------------------------------------------------------------------------
    const size_t frame_bytes = size_t(max_w_) * max_h_ * 4;
    map_size_ = NITID_DLSS5_FRAME_OFFSET + 2 * frame_bytes;
    const std::string path = "/dev/shm/nitid-dlss5-" + std::to_string(getpid()) + "-" +
                             std::to_string(reinterpret_cast<uintptr_t>(this) & 0xffffff);
    int fd = open(path.c_str(), O_RDWR | O_CREAT | O_TRUNC | O_CLOEXEC, 0600);
    if (fd < 0 || ftruncate(fd, off_t(map_size_)) != 0) {
        if (fd >= 0) close(fd), unlink(path.c_str());
        return fail("can't create " + path + ": " + std::strerror(errno));
    }
    void* m = mmap(nullptr, map_size_, PROT_READ | PROT_WRITE, MAP_SHARED, fd, 0);
    close(fd);
    if (m == MAP_FAILED) {
        unlink(path.c_str());
        return fail("can't map the shared file");
    }
    sh_ = static_cast<NitidDlss5Shared*>(m);
    frames_ = static_cast<uint8_t*>(m) + NITID_DLSS5_FRAME_OFFSET;
    sh_->magic = NITID_DLSS5_MAGIC;
    sh_->version = NITID_DLSS5_VERSION;
    sh_->nitid_pid = getpid();
    sh_->max_width = max_w_;
    sh_->max_height = max_h_;
    sh_->file_size = map_size_;

    // ---- the helper, under Proton -------------------------------------------------------------------------------
    std::error_code ec;
    const fs::path cache = setup_.cache_dir;
    const fs::path prefix = cache / "prefix" / setup_.proton.name;  // one per Proton (they upgrade prefixes)
    fs::create_directories(prefix, ec);
    fs::create_directories(cache / "ngx", ec);
    const std::string proton = (fs::path(setup_.proton.dir) / "proton").string();
    const std::string exe = (fs::path(setup_.helper_dir) / "nitid-dlss5-helper.exe").string();
    const std::string a_file = winpath(path), a_dll = winpath(setup_.dll), a_data = winpath((cache / "ngx").string());
    const char* argv[] = {proton.c_str(), "run", exe.c_str(), a_file.c_str(), a_dll.c_str(), a_data.c_str(), nullptr};

    std::vector<std::string> env_s;
    for (char** e = environ; *e; ++e) {
        std::string_view v(*e);
        if (v.starts_with("STEAM_COMPAT_DATA_PATH=") || v.starts_with("STEAM_COMPAT_CLIENT_INSTALL_PATH=")) continue;
        env_s.emplace_back(v);
    }
    env_s.push_back("STEAM_COMPAT_DATA_PATH=" + prefix.string());
    env_s.push_back("STEAM_COMPAT_CLIENT_INSTALL_PATH=" + setup_.steam_dir);
    if (!std::getenv("WINEDEBUG")) env_s.push_back("WINEDEBUG=-all");
    std::vector<char*> envp;
    for (auto& s : env_s) envp.push_back(s.data());
    envp.push_back(nullptr);

    const std::string log_path = (cache / "helper.log").string();
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 1, log_path.c_str(), O_WRONLY | O_CREAT | O_TRUNC, 0644);
    posix_spawn_file_actions_adddup2(&fa, 1, 2);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawnattr_t at;
    posix_spawnattr_init(&at);
    posix_spawnattr_setflags(&at, POSIX_SPAWN_SETPGROUP);  // its own process group: stop() can end all of it
    posix_spawnattr_setpgroup(&at, 0);
    pid_t pid = -1;
    const int err = posix_spawn(&pid, proton.c_str(), &fa, &at, const_cast<char**>(argv), envp.data());
    posix_spawn_file_actions_destroy(&fa);
    posix_spawnattr_destroy(&at);
    if (err != 0) {
        unlink(path.c_str());
        return fail("can't start Proton: " + std::string(std::strerror(err)));
    }
    child_ = pid;
    log::info("DLSS 5: starting the helper under {} ({}), log {}", setup_.proton.name, setup_.proton.version, log_path);

    // ---- wait until it is ready -----------------------------------------------------------------------------------
    while (sh_->state == NITID_DLSS5_STARTING) {
        if (abort_) return unlink(path.c_str()), void();
        int st = 0;
        if (waitpid(child_, &st, WNOHANG) == child_) {
            child_ = -1;
            unlink(path.c_str());
            return fail("the helper stopped while starting (see " + log_path + ")");
        }
        if (ms_since(t0) > kStartTimeoutMs) {
            unlink(path.c_str());
            return fail("the helper did not start within 2 minutes (see " + log_path + ")");
        }
        usleep(5000);
    }
    __atomic_thread_fence(__ATOMIC_ACQUIRE);
    unlink(path.c_str());  // both sides have it mapped; nothing is left behind if either crashes
    if (sh_->state != NITID_DLSS5_READY) return fail(sh_->message[0] ? sh_->message : "the helper failed");
    {
        std::lock_guard lk(mu_);
        note_ = std::string(sh_->message) + ", Proton " + setup_.proton.name;
    }
    log::info("DLSS 5: {} after {:.0f} ms", note(), ms_since(t0));
    state_ = State::Ready;
}

bool Client::run(CUdeviceptr frame, uint32_t w, uint32_t h, bool reset, std::span<const Dlss5Layer> layers)
{
    if (state_ != State::Ready) return false;
    const size_t bytes = size_t(w) * h * 4, frame_bytes = size_t(max_w_) * max_h_ * 4;
    if (!registered_) {
        // DMA straight into the shared pages (else CUDA copies through its own staging: slower, still works).
        registered_ = cuMemHostRegister(frames_, 2 * frame_bytes, CU_MEMHOSTREGISTER_PORTABLE) == CUDA_SUCCESS;
        if (!registered_) log::warn("DLSS 5: can't register the shared frames with CUDA (slower copies)");
    }
    NITID_CU(cuMemcpyDtoHAsync(frames_, frame, bytes, cuda_.stream));
    cuda_.sync();
    sh_->width = w;
    sh_->height = h;
    sh_->reset = reset;
    static_assert(kMaxDlss5Layers == NITID_DLSS5_MAX_LAYERS);
    const size_t n = std::clamp<size_t>(layers.size(), 1, NITID_DLSS5_MAX_LAYERS);
    sh_->layer_count = uint32_t(n);
    for (size_t i = 0; i < n; ++i) {
        const Dlss5Layer& l = i < layers.size() ? layers[i] : Dlss5Layer{};
        NitidDlss5Layer& o = sh_->layers[i];
        o.enabled = l.enabled;
        o.style = std::min(unsigned(l.style), 2u);
        o.intensity = std::clamp(l.intensity, 0.0f, 1.0f);
        o.local_tone = std::clamp(l.local_tone, 0.0f, 1.0f);
        o.local_structure = std::clamp(l.local_structure, 0.0f, 1.0f);
        o.skin_structure = l.skin < 0 ? -1.0f : std::min(l.skin, 2.0f);  // -1: follows local structure (tests/v0.7/02)
        o.strength = std::clamp(l.strength, 0.0f, 2.0f);
        o.light = std::clamp(l.light, 0.0f, 2.0f);
        o.colour = std::clamp(l.colour, 0.0f, 2.0f);
    }
    const uint32_t seq = sh_->seq_req + 1;
    __atomic_store_n(&sh_->seq_req, seq, __ATOMIC_RELEASE);
    const auto t0 = Clock::now();
    int spins = 0;
    while (__atomic_load_n(&sh_->seq_resp, __ATOMIC_ACQUIRE) != seq) {
        if ((++spins & 1023) == 0) {
            if (ms_since(t0) > kFrameTimeoutMs) return fail("the helper stopped answering"), false;
            int st = 0;
            if (child_ > 0 && waitpid(child_, &st, WNOHANG) == child_) {
                child_ = -1;
                return fail("the helper exited (see " + setup_.cache_dir + "/helper.log)"), false;
            }
        }
        sched_yield();
    }
    gpu_ms_ = sh_->gpu_ms;
    for (size_t i = 0; i < layer_gpu_ms_.size(); ++i) layer_gpu_ms_[i] = sh_->layer_gpu_ms[i];
    created_ = sh_->created != 0;
    if (sh_->result != 1) return fail(sh_->message[0] ? sh_->message : "DLSS NR failed"), false;
    NITID_CU(cuMemcpyHtoDAsync(frame, frames_ + frame_bytes, bytes, cuda_.stream));
    return true;
}

void Client::stop()
{
    abort_ = true;
    if (thread_.joinable()) thread_.join();
    if (sh_) sh_->quit = 1;
    if (child_ > 0) {
        const auto t0 = Clock::now();
        int st = 0;
        while (waitpid(child_, &st, WNOHANG) == 0) {
            if (ms_since(t0) > 2000) {
                // The helper itself is not in Proton's process group (Wine starts it in its own): end it by its pid.
                if (sh_ && sh_->helper_pid > 0) kill(sh_->helper_pid, SIGKILL);
                kill(-child_, SIGTERM);
                waitpid(child_, &st, 0);
                break;
            }
            usleep(5000);
        }
        child_ = -1;
    } else if (sh_ && sh_->helper_pid > 0 && sh_->state == NITID_DLSS5_READY) {
        // (Proton already exited but left the helper: give it the same 2 s, then end it.)
        const auto t0 = Clock::now();
        while (kill(sh_->helper_pid, 0) == 0 && ms_since(t0) < 2000) usleep(5000);
        if (kill(sh_->helper_pid, 0) == 0) kill(sh_->helper_pid, SIGKILL);
    }
    if (registered_) {
        cuda_.sync();
        cuMemHostUnregister(frames_);
        registered_ = false;
    }
    if (sh_) munmap(sh_, map_size_);
    sh_ = nullptr;
    frames_ = nullptr;
}

} // namespace nitid::dlss5
