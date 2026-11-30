#include "camera_setup.hpp"

#include <fcntl.h>
#include <linux/videodev2.h>
#include <signal.h>
#include <spawn.h>
#include <sys/ioctl.h>
#include <sys/utsname.h>
#include <sys/wait.h>
#include <unistd.h>

#include <algorithm>
#include <chrono>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>

extern char** environ;

namespace nitid_app {

namespace fs = std::filesystem;

namespace {

// Fixed paths: nothing is looked up in PATH.
const char* kPkexec = "/usr/bin/pkexec";

std::string first_existing(std::initializer_list<const char*> paths)
{
    for (const char* p : paths)
        if (access(p, X_OK) == 0) return p;
    return {};
}

std::string modprobe_path() { return first_existing({"/usr/bin/modprobe", "/usr/sbin/modprobe", "/sbin/modprobe"}); }
std::string ctl_path() { return first_existing({"/usr/bin/v4l2loopback-ctl", "/usr/sbin/v4l2loopback-ctl"}); }

bool driver_loaded() { return fs::exists("/sys/module/v4l2loopback"); }

// Installed for the running kernel: modprobe finds it through modules.dep (DKMS adds it there).
bool driver_installed()
{
    utsname u{};
    if (uname(&u) != 0) return true;  // can't tell: let modprobe say
    for (const char* root : {"/lib/modules/", "/usr/lib/modules/"}) {
        std::ifstream dep(std::string(root) + u.release + "/modules.dep");
        if (!dep) continue;
        for (std::string line; std::getline(dep, line);)
            if (line.find("/v4l2loopback.ko") != std::string::npos) return true;
        return false;
    }
    return true;
}

std::string first_line(const std::string& s)
{
    std::string l = s.substr(0, s.find('\n'));
    while (!l.empty() && (l.back() == '\r' || l.back() == ' ')) l.pop_back();
    return l;
}

} // namespace

std::string camera_load_command()
{
    return std::format("sudo modprobe v4l2loopback devices=1 exclusive_caps=1 card_label=\"{}\"", kCameraLabel);
}

std::vector<LoopbackDevice> loopback_devices()
{
    std::vector<std::string> devs;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator("/sys/class/video4linux", ec)) devs.push_back("/dev/" + e.path().filename().string());
    std::sort(devs.begin(), devs.end(), [](const std::string& a, const std::string& b) {
        return a.size() != b.size() ? a.size() < b.size() : a < b;  // video2 before video10
    });
    std::vector<LoopbackDevice> out;
    for (const auto& d : devs) {
        const int fd = open(d.c_str(), O_RDWR | O_NONBLOCK | O_CLOEXEC);
        if (fd < 0) continue;
        v4l2_capability cap{};
        const bool ok = ioctl(fd, VIDIOC_QUERYCAP, &cap) == 0 &&
                        std::string(reinterpret_cast<const char*>(cap.driver)).find("loopback") != std::string::npos;
        close(fd);
        if (ok) out.push_back({d, reinterpret_cast<const char*>(cap.card)});
    }
    return out;
}

CameraCheck check_camera()
{
    using Need = CameraCheck::Need;
    const bool can_ask = access(kPkexec, X_OK) == 0;
    const std::string by_hand = "load it by hand: " + camera_load_command();
    if (!driver_loaded()) {
        if (!driver_installed())
            return {Need::Impossible, {}, "the virtual camera needs v4l2loopback: install the v4l2loopback-dkms package, then try again"};
        if (!can_ask || modprobe_path().empty())
            return {Need::Impossible, {}, "v4l2loopback isn't loaded and polkit's pkexec isn't installed: " + by_hand};
        return {Need::LoadDriver, {}, {}};
    }
    const auto devs = loopback_devices();
    for (const auto& d : devs)
        if (d.name == kCameraLabel) return {Need::Ready, d.path, {}};
    // Loaded by another program (OBS: "OBS Virtual Camera"): add Nitid's own device rather than share that one.
    if (can_ask && !ctl_path().empty() && fs::exists("/dev/v4l2loopback")) return {Need::AddDevice, {}, {}};
    if (!devs.empty())
        return {Need::Ready, devs.front().path,
                std::format("using {} (\"{}\"); for a device of Nitid's own install v4l2loopback-utils", devs.front().path, devs.front().name)};
    return {Need::Impossible, {}, "v4l2loopback is loaded without a device this user can open; unload it (sudo modprobe -r v4l2loopback), then " + by_hand};
}

CameraSetup::~CameraSetup()
{
    if (!thread_.joinable()) return;
    if (!done_ && pid_ > 0) kill(pid_, SIGTERM);  // closes the prompt (pkexec still runs as this user until then)
    thread_.join();
}

bool CameraSetup::start(CameraCheck::Need need)
{
    if (running()) return false;
    if (thread_.joinable()) thread_.join();
    done_ = false;
    result_ = {};
    thread_ = std::thread([this, need] { run(need); });
    return true;
}

bool CameraSetup::take_result(Result& out)
{
    if (!thread_.joinable() || !done_) return false;
    thread_.join();
    out = std::move(result_);
    return true;
}

void CameraSetup::run(CameraCheck::Need need)
{
    const bool load = need == CameraCheck::Need::LoadDriver;
    const std::string label = std::format("card_label={}", kCameraLabel);  // one argument: modprobe quotes the space
    std::vector<std::string> args = load ? std::vector<std::string>{kPkexec, modprobe_path(), "v4l2loopback", "devices=1",
                                                                    "exclusive_caps=1", label}
                                         : std::vector<std::string>{kPkexec, ctl_path(), "add", "-n", kCameraLabel, "-x", "1"};
    std::vector<char*> argv;
    for (auto& a : args) argv.push_back(a.data());
    argv.push_back(nullptr);

    auto finish = [this](bool ok, std::string device, std::string note) {
        result_ = {ok, std::move(device), std::move(note)};
        done_ = true;
    };

    // stdin: nothing (no text prompt in a terminal: the desktop's prompt); stdout + stderr: read for the message.
    int pipefd[2];
    if (pipe2(pipefd, O_CLOEXEC) != 0) return finish(false, {}, std::format("virtual camera: pipe: {}", std::strerror(errno)));
    posix_spawn_file_actions_t fa;
    posix_spawn_file_actions_init(&fa);
    posix_spawn_file_actions_addopen(&fa, 0, "/dev/null", O_RDONLY, 0);
    posix_spawn_file_actions_adddup2(&fa, pipefd[1], 1);
    posix_spawn_file_actions_adddup2(&fa, pipefd[1], 2);
    pid_t pid = 0;
    const int rc = posix_spawn(&pid, kPkexec, &fa, nullptr, argv.data(), environ);
    posix_spawn_file_actions_destroy(&fa);
    close(pipefd[1]);
    if (rc != 0) {
        close(pipefd[0]);
        return finish(false, {}, std::format("virtual camera: can't run pkexec: {}", std::strerror(rc)));
    }
    pid_ = pid;
    std::string output;
    char buf[512];
    for (ssize_t n; (n = read(pipefd[0], buf, sizeof buf)) != 0;) {
        if (n < 0 && errno == EINTR) continue;
        if (n < 0) break;
        output.append(buf, size_t(n));
    }
    close(pipefd[0]);
    int status = 0;
    while (waitpid(pid, &status, 0) < 0 && errno == EINTR) {}
    pid_ = 0;
    const std::string what = load ? "load the driver" : "add Nitid's camera device";
    if (!WIFEXITED(status)) return finish(false, {}, "virtual camera: the password prompt was closed");
    const int code = WEXITSTATUS(status);
    // pkexec: 126 = the prompt was dismissed (some agents), 127 = not authorized (KDE's Cancel, a wrong password) or no
    // prompt at all ("No authentication agent found").
    if (code == 127 && output.find("authentication agent") != std::string::npos)
        return finish(false, {}, std::format("virtual camera: this desktop has no password prompt (polkit agent) to {}; {}", what,
                                             camera_load_command()));
    if (code == 126 || code == 127)
        return finish(false, {}, "virtual camera: not set up (the password prompt was cancelled, or the password was wrong)");
    if (code != 0)
        return finish(false, {}, std::format("virtual camera: couldn't {} ({} exited with {}{})", what, load ? "modprobe" : "v4l2loopback-ctl",
                                             code, output.empty() ? "" : ": " + first_line(output)));

    // The new device node: udev gives this user access a moment after it appears.
    const auto until = std::chrono::steady_clock::now() + std::chrono::seconds(3);
    for (;;) {
        for (const auto& d : loopback_devices())
            if (d.name == kCameraLabel) return finish(true, d.path, {});
        if (std::chrono::steady_clock::now() > until) break;
        std::this_thread::sleep_for(std::chrono::milliseconds(100));
    }
    return finish(false, {}, std::format("virtual camera: the device was made{} but this user can't open it (not in the video "
                                         "group?)", output.empty() ? "" : " (" + first_line(output) + ")"));
}

} // namespace nitid_app
