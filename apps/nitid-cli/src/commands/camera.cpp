// nitid-cli camera: plays a video file through Nitid in real time into a virtual camera (v4l2loopback), so other
// programs (browsers, OBS, Discord, Zoom) can use the enhanced video as a webcam. Loops by default.
//
//   nitid-cli camera in.mp4 [--device /dev/video42] [--camera-size 1920x1080] [settings options] [--seconds 60]
// (The player sends what it shows, screen capture included: nitid --camera ...)
#include "commands/commands.hpp"
#include "settings_options.hpp"

#include <nitid/nitid.hpp>

#include <chrono>
#include <cstdio>
#include <memory>
#include <print>
#include <thread>

namespace nitid_cli {

namespace {

struct CameraCmdOptions {
    std::string file;
    std::string device;
    std::string size = "1920x1080";
    double max_fps = 60;
    double seconds = 0;
    bool once = false;
    nitid_apps::SettingsOptions settings;
    std::string proton;
};

int run(const CameraCmdOptions& o)
{
    nitid::Settings s;
    if (std::string err = o.settings.build(s); !err.empty()) {
        std::println(stderr, "nitid-cli camera: {}", err);
        return 2;
    }
    nitid::CameraOptions co;
    co.device = o.device;
    co.max_fps = o.max_fps;
    if (std::sscanf(o.size.c_str(), "%ux%u", &co.width, &co.height) != 2) {
        std::println(stderr, "--camera-size must look like 1920x1080");
        return 2;
    }
    nitid::EngineOptions eo;
    eo.proton = o.proton;
    auto engine = nitid::Engine::create(eo);
    engine->set_settings(s);
    nitid::OpenOptions oo;
    oo.loop = !o.once;
    const auto src = engine->open_file(o.file, oo);
    engine->set_headless_output(co.width, co.height);  // upscale to the camera's size
    if (s.enhance != nitid::Enhance::Off) engine->wait_for_effects();
    engine->start_camera(co);
    const double fps = engine->headless_fps();
    std::println("Camera    {} {}x{} (YUYV), up to {:.0f} fps", engine->stats().camera_device, co.width, co.height, co.max_fps);
    std::println("Input     {} ({}x{} @ {:.3f} fps){}, output {}x{} @ {:.3f} fps", src.name, src.width, src.height, src.fps,
                 oo.loop ? ", looping" : "", engine->headless_width(), engine->headless_height(), fps);
    std::println("Settings  upscaling {}, enhance {}, picture {}, frame gen {}", nitid::upscaling_name(s), nitid::enhance_name(s),
                 nitid::adjust_name(s.adjust), nitid::frame_gen_name(s));
    std::println("Running: open the camera in another program. Ctrl+C stops.");

    // Real time: frame n is due at n / fps after the start.
    using clk = std::chrono::steady_clock;
    const auto t0 = clk::now();
    long n = 0, late = 0;
    while (o.seconds <= 0 || n < long(o.seconds * fps)) {
        const auto due = t0 + std::chrono::duration_cast<clk::duration>(std::chrono::duration<double>(n / fps));
        if (clk::now() > due + std::chrono::milliseconds(50)) ++late;
        std::this_thread::sleep_until(due);
        if (!engine->render_headless()) break;
        ++n;
        if (!engine->camera_active()) {
            std::println(stderr, "nitid-cli camera: {}", engine->stats().camera_note);
            return 1;
        }
    }
    const auto st = engine->stats();
    std::println("Sent {} frames to {} in {:.1f} s ({} late by more than 50 ms)", st.camera_frames, st.camera_device,
                 std::chrono::duration<double>(clk::now() - t0).count(), late);
    return 0;
}

} // namespace

Runner add_camera_command(CLI::App& app)
{
    auto o = std::make_shared<CameraCmdOptions>();
    auto* cmd = app.add_subcommand("camera", "Play a video through Nitid in real time into a virtual camera (v4l2loopback)");
    cmd->add_option("file", o->file, "Video file")->required()->check(CLI::ExistingFile);
    cmd->add_option("--device", o->device, "v4l2loopback device (default: the first one found)");
    cmd->add_option("--camera-size", o->size, "Camera size WxH (the video is upscaled to fit it)")->capture_default_str();
    cmd->add_option("--max-fps", o->max_fps, "At most this many frames per second to the camera")->capture_default_str();
    cmd->add_option("--seconds", o->seconds, "Stop after this long (default: until Ctrl+C)");
    cmd->add_flag("--once", o->once, "Play the file once instead of looping");
    nitid::Settings base;  // like export: VSR high, no frame generation unless asked
    base.frame_gen = nitid::FrameGen::Off;
    base.frame_gen_multiplier = 2;
    o->settings.add(*cmd, base);
    cmd->add_option("--proton", o->proton, "DLSS 5: Proton from Steam (e.g. GE-Proton11-12) or its folder");
    return [cmd, o]() -> int { return *cmd ? run(*o) : -1; };
}

} // namespace nitid_cli
