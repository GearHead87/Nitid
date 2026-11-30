#pragma once

// The virtual camera's device (v4l2loopback), shared by nitid and nitid-qt.
//
// check() says what F10 needs: Nitid's device ("Nitid Camera") is there, or the driver must be loaded, or a device
// added to a driver another program loaded (OBS loads it with its own "OBS Virtual Camera" device; Nitid doesn't
// take that one). Both need root: CameraSetup runs the one fixed command through polkit (pkexec), so the desktop
// shows its own password prompt and checks the password; Nitid never sees it and never runs as root itself.
// The command is started directly (no shell), from fixed paths, with fixed arguments.
#include <atomic>
#include <string>
#include <thread>
#include <vector>

namespace nitid_app {

inline constexpr const char* kCameraLabel = "Nitid Camera";

struct LoopbackDevice {
    std::string path;  // /dev/videoN
    std::string name;  // the card label ("Nitid Camera", "OBS Virtual Camera", ...)
};

// The v4l2loopback devices this user can open, in device order.
std::vector<LoopbackDevice> loopback_devices();

struct CameraCheck {
    enum class Need {
        Ready,       // device: the camera can start
        LoadDriver,  // the driver is installed but not loaded: modprobe (root)
        AddDevice,   // loaded without a Nitid device: v4l2loopback-ctl add (root)
        Impossible,  // note says why and what to do
    };
    Need need = Need::Impossible;
    std::string device;  // Ready
    std::string note;    // Ready: why a device that isn't Nitid's is used; Impossible: the reason
};

CameraCheck check_camera();

// The root step in the background (the password prompt can stay open for minutes; the player keeps running).
class CameraSetup {
public:
    struct Result {
        bool ok = false;
        std::string device;  // ok: Nitid's device, ready to open
        std::string note;    // !ok: what went wrong and what to do
    };

    CameraSetup() = default;
    ~CameraSetup();  // ends a pending prompt (stops pkexec) and waits for the thread
    CameraSetup(const CameraSetup&) = delete;
    CameraSetup& operator=(const CameraSetup&) = delete;

    // Starts pkexec for need (LoadDriver / AddDevice). Returns false if one is still running.
    bool start(CameraCheck::Need need);
    bool running() const { return thread_.joinable() && !done_; }
    // A finished run's result (once; false while running or when none ran).
    bool take_result(Result& out);

private:
    void run(CameraCheck::Need need);

    std::thread thread_;
    std::atomic<bool> done_{false};
    std::atomic<int> pid_{0};
    Result result_;  // written by the thread before done_
};

// The modprobe line for doing it by hand (messages).
std::string camera_load_command();

} // namespace nitid_app
