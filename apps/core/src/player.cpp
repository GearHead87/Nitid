#include "player.hpp"

#include "stats_text.hpp"

#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <cmath>
#include <ctime>
#include <filesystem>
#include <format>
#include <fstream>
#include <print>

namespace nitid_app {

namespace {

double seconds_since(std::chrono::steady_clock::time_point t0)
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now() - t0).count();
}

void print_help(const KeyMap& keys)
{
    std::println("Keys (F1 shows them in the window; change them in {}):", KeyMap::default_path());
    for (const auto& a : actions())
        if (auto k = keys.keys_text(a.action); !k.empty()) std::println("  {:<14} {}", k, a.help);
}

std::string size_text(std::uint64_t bytes) { return std::format("{:.1f} MB", double(bytes) / 1e6); }

} // namespace

std::string default_record_dir()
{
    namespace fs = std::filesystem;
    const char* home = std::getenv("HOME");
    fs::path videos = home ? fs::path(home) / "Videos" : fs::path(".");
    fs::path conf = std::getenv("XDG_CONFIG_HOME") && *std::getenv("XDG_CONFIG_HOME") ? fs::path(std::getenv("XDG_CONFIG_HOME"))
                                                                                      : fs::path(home ? home : ".") / ".config";
    std::ifstream f(conf / "user-dirs.dirs");
    for (std::string line; std::getline(f, line);) {
        if (!line.starts_with("XDG_VIDEOS_DIR=")) continue;
        std::string v = line.substr(15);
        if (v.size() >= 2 && v.front() == '"' && v.back() == '"') v = v.substr(1, v.size() - 2);
        if (v.starts_with("$HOME") && home) v = std::string(home) + v.substr(5);
        if (!v.empty()) videos = v;
    }
    return (videos / "Nitid").string();
}

Player::Player(AppOptions options, Hooks hooks) : opts_(std::move(options)), hooks_(std::move(hooks)), settings_(opts_.settings) {}

Player::~Player() = default;

void Player::notice(const std::string& text)
{
    if (hooks_.notice) hooks_.notice(text);
}

void Player::title_changed()
{
    if (hooks_.title_changed) hooks_.title_changed();
}

double Player::now() const { return seconds_since(t_start_); }

void Player::load_keys()
{
    for (const auto& w : keys_.load(KeyMap::default_path())) std::println(stderr, "keys: {}", w);
}

nitid::Engine& Player::create_engine(const std::vector<std::string>& instance_extensions)
{
    nitid::EngineOptions eo;
    eo.instance_extensions = instance_extensions;
    eo.validation = opts_.validation;
    eo.proton = opts_.proton;
    engine_ = nitid::Engine::create(eo);
    const auto& caps = engine_->capabilities();
    std::println("GPU {} (driver {}), VFX {}: upscaling {}, frame generation {}", caps.gpu_name, caps.driver_version,
                 caps.vfx_version.empty() ? "not found" : caps.vfx_version, caps.super_res ? "yes" : "no",
                 caps.frame_gen ? "yes" : "no");
    if (!caps.vfx_error.empty()) std::println("  VFX: {}", caps.vfx_error);
    if (caps.dlss5) std::println("DLSS 5: available (Proton {})", caps.dlss5_proton);
    else if (opts_.settings.enhance != nitid::Enhance::Off) std::println("DLSS 5: not available: {}", caps.dlss5_error);
    return *engine_;
}

void Player::configure_engine()
{
    engine_->set_settings(settings_);
    engine_->set_volume(float(opts_.volume));
    engine_->set_audio_delay(opts_.audio_delay_ms / 1000.0);
    engine_->set_compare_split(float(opts_.compare_split));
}

void Player::start()
{
    if (opts_.capture_screen) open_live("");
    else if (!opts_.pipewire.empty()) open_live(opts_.pipewire);
    else if (!opts_.file.empty() && open_file(opts_.file) && opts_.start_s > 0) engine_->seek(opts_.start_s);
    if (!opts_.record_file.empty()) toggle_record(opts_.record_file);
    if (opts_.camera_start) toggle_camera();
    print_help(keys_);

    t_start_ = t_title_ = t_stats_ = clock_type::now();
    first_frame_ = true;
    captures_requested_ = !opts_.capture_at.empty();
    exit_at_end_ = opts_.exit_at_end || opts_.quit_after_s > 0 || captures_requested_;
    frames_after_capture_ = 0;
}

bool Player::open_file(const std::string& path)
{
    try {
        source_ = engine_->open_file(path, opts_.open);
    } catch (const nitid::Error& e) {
        error_ = e.what();
        has_source_ = false;
        std::println(stderr, "nitid: {}", error_);
        title_changed();
        return false;
    }
    has_source_ = true;
    ended_ = false;
    error_.clear();
    std::println("Opened {} ({} {}x{} @ {:.3f} fps, {})", source_.name, source_.codec, source_.width, source_.height,
                 source_.fps, source_.decoder);
    std::println("Sound: {}", source_.audio);
    if (hooks_.file_opened) hooks_.file_opened(source_);
    title_changed();
    return true;
}

void Player::open_live(const std::string& target)
{
    try {
        nitid::ScreenCaptureOptions sc;
        sc.remember = opts_.remember_capture;
        source_ = target.empty() ? engine_->open_screen_capture(sc) : engine_->open_pipewire(target);
    } catch (const nitid::Error& e) {
        error_ = e.what();
        has_source_ = false;
        return;
    }
    has_source_ = true;
    ended_ = false;
    error_.clear();
    std::println("Live input: {}", source_.name);
    title_changed();
}

void Player::toggle_camera()
{
    if (engine_->camera_active()) {
        engine_->stop_camera();
        was_camera_ = false;
        std::println("Virtual camera off");
        notice("virtual camera off");
        return;
    }
    if (camera_setup_.running()) {
        notice("virtual camera: waiting for the password prompt");
        return;
    }
    if (!opts_.camera_device.empty()) return start_camera(opts_.camera_device);
    const CameraCheck c = check_camera();
    switch (c.need) {
        case CameraCheck::Need::Ready:
            if (!c.note.empty()) std::println("Virtual camera: {}", c.note);
            return start_camera(c.device);
        case CameraCheck::Need::Impossible:
            camera_note_ = c.note;
            std::println(stderr, "Virtual camera: {}", c.note);
            notice("virtual camera: " + c.note);
            return;
        case CameraCheck::Need::LoadDriver:
        case CameraCheck::Need::AddDevice: {
            const bool load = c.need == CameraCheck::Need::LoadDriver;
            camera_setup_.start(c.need);
            camera_note_.clear();
            std::println("Virtual camera: asking for permission to {} (polkit)",
                         load ? "load the v4l2loopback driver" : "add Nitid's device to v4l2loopback");
            notice(load ? "virtual camera: enter your password to load the camera driver"
                        : "virtual camera: enter your password to add Nitid's camera device");
            return;
        }
    }
}

void Player::start_camera(const std::string& device)
{
    nitid::CameraOptions co;
    co.device = device;
    co.width = opts_.camera_w;
    co.height = opts_.camera_h;
    try {
        engine_->start_camera(co);
    } catch (const nitid::Error& e) {
        camera_note_ = e.what();
        std::println(stderr, "{}", e.what());
        notice(e.what());
        return;
    }
    camera_note_.clear();
    was_camera_ = true;
    const auto dev = engine_->stats().camera_device;
    std::println("Virtual camera on: {} ({}x{})", dev, co.width, co.height);
    notice(std::format("virtual camera: {} ({}x{}), F10 stops", dev, co.width, co.height));
}

std::string Player::camera_note() const
{
    if (camera_setup_.running()) return "Waiting for permission (your desktop's password prompt)...";
    if (!camera_note_.empty()) return camera_note_;
    return engine_->stats().camera_note;
}

void Player::toggle_record(const std::string& path)
{
    if (!has_source_) return;
    if (engine_->recording()) {
        const auto r = engine_->stop_recording();
        was_recording_ = false;
        std::println("Recording saved: {} ({} frames, {:.1f} s, {}, sound {})", r.path, r.frames, r.duration_s, size_text(r.bytes), r.audio);
        notice(std::format("saved {} ({:.1f} s, {})", std::filesystem::path(r.path).filename().string(), r.duration_s, size_text(r.bytes)));
        return;
    }
    nitid::RecordOptions ro;
    ro.codec = opts_.record_codec;
    ro.quality = opts_.record_quality;
    ro.path = path;
    if (ro.path.empty()) {
        const std::string dir = opts_.record_dir.empty() ? default_record_dir() : opts_.record_dir;
        std::error_code ec;
        std::filesystem::create_directories(dir, ec);
        const auto now = std::chrono::system_clock::now();
        const std::time_t tt = std::chrono::system_clock::to_time_t(now);
        std::tm tm{};
        localtime_r(&tt, &tm);
        char name[64];
        std::strftime(name, sizeof name, "nitid-%Y-%m-%d-%H%M%S.mkv", &tm);
        ro.path = (std::filesystem::path(dir) / name).string();
    }
    try {
        engine_->start_recording(ro);
    } catch (const nitid::Error& e) {
        notice(std::string("can't record: ") + e.what());
        return;
    }
    was_recording_ = true;
    std::println("Recording to {}", ro.path);
    notice("recording (F9 stops): " + std::filesystem::path(ro.path).filename().string());
}

void Player::next_preset()
{
    const auto names = nitid::list_presets();
    if (names.empty()) {
        notice("no presets saved yet (Settings panel: Presets)");
        return;
    }
    auto it = std::upper_bound(names.begin(), names.end(), last_preset_);
    if (it == names.end()) it = names.begin();
    nitid::Settings t;
    std::string err;
    if (!nitid::load_preset(*it, t, &err)) {
        notice(err);
        return;
    }
    t.compare = settings_.compare;
    settings_ = t;
    last_preset_ = *it;
    apply_settings();
    std::println("Preset: {}", *it);
    notice("preset: " + *it);
}

void Player::set_lut(const std::string& path)
{
    settings_.adjust.lut = path;
    apply_settings();
}

void Player::apply_settings()
{
    engine_->set_settings(settings_);
    title_changed();
}

std::string Player::title() const
{
    if (!has_source_) return "Nitid";
    return window_title(source_, settings_, engine_->stats(), engine_->paused());
}

void Player::before_render()
{
    const double t = now();
    if (was_camera_ && !engine_->camera_active()) {  // stopped by an error (e.g. the device went away)
        was_camera_ = false;
        notice("virtual camera stopped: " + engine_->stats().camera_note);
    }
    if (CameraSetup::Result r; camera_setup_.take_result(r)) {
        if (r.ok) {
            std::println("Virtual camera: {} ready", r.device);
            start_camera(r.device);
        } else {
            camera_note_ = r.note;
            std::println(stderr, "{}", r.note);
            notice(r.note);
        }
    }
    if (was_recording_ && !engine_->recording()) {  // the engine ended it (seek, size change, error)
        was_recording_ = false;
        const auto r = engine_->last_recording();
        std::println("Recording ended ({}): {} ({:.1f} s)", r.ended, r.path, r.duration_s);
        notice(std::format("recording saved ({}): {}", r.ended, std::filesystem::path(r.path).filename().string()));
    }

    // Test hooks.
    if (!opts_.capture_at.empty() && !first_frame_ && engine_->stats().position_s >= opts_.capture_at.front()) {
        const std::string path = std::format("{}_{:.2f}s.ppm", opts_.capture_prefix, opts_.capture_at.front());
        if (!hooks_.capture_window || !hooks_.capture_window(path)) engine_->capture_next_window_frame(path);
        opts_.capture_at.erase(opts_.capture_at.begin());
    }
    if (!opts_.test_seeks.empty() && t >= opts_.test_seeks.front().first) {
        std::println("test seek: {:.2f} s -> {:.2f} s", engine_->position(), opts_.test_seeks.front().second);
        engine_->seek(opts_.test_seeks.front().second);
        opts_.test_seeks.erase(opts_.test_seeks.begin());
    }
    if (!opts_.test_keys.empty() && t >= opts_.test_keys.front().first) {
        const std::string name = opts_.test_keys.front().second;
        opts_.test_keys.erase(opts_.test_keys.begin());
        if (auto a = keys_.action_for(SDL_GetKeyFromName(name.c_str()))) {
            std::println("test key {} at {:.2f} s", name, engine_->position());
            dispatch(*a);
        } else {
            std::println(stderr, "test key {}: no action", name);
        }
    }
    if (!opts_.test_pauses.empty()) {
        auto& [at, len] = opts_.test_pauses.front();
        if (!engine_->paused() && t >= at) {
            std::println("test pause at {:.2f} s for {:.2f} s", engine_->position(), len);
            engine_->set_paused(true);
        } else if (engine_->paused() && t >= at + len) {
            engine_->set_paused(false);
            opts_.test_pauses.erase(opts_.test_pauses.begin());
        }
    }
}

bool Player::after_render(bool playing)
{
    if (has_source_) {
        if (!playing && !ended_) {
            std::println("End of video.");
            if (exit_at_end_) return false;
        }
        ended_ = !playing;
    }
    if (first_frame_ && has_source_) {
        first_frame_ = false;
        std::println("First frame on screen {:.2f} s after start (includes loading the AI models)", now());
    }
    if (captures_requested_ && opts_.capture_at.empty() && ++frames_after_capture_ > 2) return false;  // test run done
    if (seconds_since(t_title_) > 0.5) {
        title_changed();
        t_title_ = clock_type::now();
    }
    if (opts_.print_stats && has_source_ && seconds_since(t_stats_) >= 1.0) {
        std::println("{}", stats_line(settings_, engine_->stats()));
        t_stats_ = clock_type::now();
    }
    if (opts_.quit_after_s > 0 && now() >= opts_.quit_after_s) return false;
    return true;
}

void Player::finish()
{
    if (has_source_) std::println("{}", stats_report(source_, settings_, engine_->stats()));
}

void Player::dispatch(Action a)
{
    if (!handle(a) && hooks_.app_action) hooks_.app_action(a);
}

bool Player::handle(Action a)
{
    using namespace nitid;
    switch (a) {
        case Action::Quit:
        case Action::OpenFile:
        case Action::ToggleUi:
        case Action::ToggleStatsPanel:
        case Action::ToggleSettingsPanel:
        case Action::ShowHelp:
        case Action::ToggleFullscreen: return false;  // the app's
        case Action::CaptureScreen: open_live(""); return true;
        case Action::NextPreset: next_preset(); return true;
        case Action::ToggleRecord: toggle_record(); return true;
        case Action::ToggleCamera: toggle_camera(); return true;
        default: break;
    }
    if (!has_source_) return true;  // the rest needs a video
    switch (a) {
        case Action::TogglePause:
            if (ended_) {
                engine_->seek(0);
                engine_->set_paused(false);
            } else {
                engine_->set_paused(!engine_->paused());
            }
            break;
        case Action::SeekBack: engine_->seek(engine_->position() - 5); break;
        case Action::SeekForward: engine_->seek(engine_->position() + 5); break;
        case Action::SeekBackLong: engine_->seek(engine_->position() - 60); break;
        case Action::SeekForwardLong: engine_->seek(engine_->position() + 60); break;
        case Action::SeekStart: engine_->seek(0); break;
        case Action::VolumeUp: engine_->set_volume(std::min(2.0f, engine_->volume() + 0.05f)); break;
        case Action::VolumeDown: engine_->set_volume(std::max(0.0f, engine_->volume() - 0.05f)); break;
        case Action::ToggleMute: engine_->set_muted(!engine_->muted()); break;
        case Action::AudioEarlier: engine_->set_audio_delay(engine_->audio_delay() - 0.010); break;
        case Action::AudioLater: engine_->set_audio_delay(engine_->audio_delay() + 0.010); break;
        case Action::CycleUpscaler: {
            // VSR -> DLSS (when available) -> FSR 1 -> NIS -> off
            const bool dlss = engine_->capabilities().dlss_super_res;
            auto u = settings_.upscaler;
            settings_.upscaler = u == Upscaler::VfxSuperRes ? (dlss ? Upscaler::Dlss : Upscaler::Fsr1)
                                 : u == Upscaler::Dlss      ? Upscaler::Fsr1
                                 : u == Upscaler::Fsr1      ? Upscaler::Nis
                                 : u == Upscaler::Nis       ? Upscaler::Off
                                                            : Upscaler::VfxSuperRes;
            break;
        }
        case Action::CycleUpscalerQuality: {
            int q = int(settings_.super_res_quality) + 1;
            settings_.super_res_quality = SuperResQuality(q > int(SuperResQuality::Ultra) ? int(SuperResQuality::Low) : q);
            break;
        }
        case Action::ToggleFrameGen:
            if (settings_.frame_gen != FrameGen::Off) last_frame_gen_ = settings_.frame_gen;
            settings_.frame_gen = settings_.frame_gen == FrameGen::Off ? last_frame_gen_ : FrameGen::Off;
            break;
        case Action::CycleFrameGenQuality:
            if (settings_.frame_gen == FrameGen::DlssFrameGen)
                settings_.dlss_frame_gen_mode = settings_.dlss_frame_gen_mode == DlssFrameGenMode::Full ? DlssFrameGenMode::Lite
                                                                                                        : DlssFrameGenMode::Full;
            else
                settings_.frame_gen_quality = FrameGenQuality((int(settings_.frame_gen_quality) + 1) % 3);
            break;
        case Action::SwitchFrameGenKind:
            if (settings_.frame_gen == FrameGen::DlssFrameGen) settings_.frame_gen = FrameGen::VfxFrameGen;
            else if (engine_->capabilities().dlss_frame_gen) settings_.frame_gen = FrameGen::DlssFrameGen;
            break;
        case Action::ToggleEnhance:
            settings_.enhance = settings_.enhance == Enhance::Off ? Enhance::Dlss5 : Enhance::Off;
            break;
        case Action::CycleEnhanceStyle:
            settings_.dlss5_layers[0].style = Dlss5Style((int(settings_.dlss5_layers[0].style) + 1) % 3);
            break;
        case Action::EnhanceWeaker:
            settings_.dlss5_layers[0].intensity = std::max(0.0f, std::round(settings_.dlss5_layers[0].intensity * 10 - 1) / 10);
            break;
        case Action::EnhanceStronger:
            settings_.dlss5_layers[0].intensity = std::min(1.0f, std::round(settings_.dlss5_layers[0].intensity * 10 + 1) / 10);
            break;
        case Action::MultiplierMatchDisplay: settings_.frame_gen_multiplier = 0; break;
        case Action::Multiplier2: settings_.frame_gen_multiplier = 2; break;
        case Action::Multiplier3: settings_.frame_gen_multiplier = 3; break;
        case Action::Multiplier4: settings_.frame_gen_multiplier = 4; break;
        case Action::Multiplier6: settings_.frame_gen_multiplier = 6; break;
        case Action::ToggleSceneCuts: settings_.scene_cut_detection = !settings_.scene_cut_detection; break;
        case Action::ToggleCompare: settings_.compare = !settings_.compare; break;
        case Action::ToggleLiveMode:
            settings_.live_mode = settings_.live_mode == LiveMode::Smooth ? LiveMode::LowLatency : LiveMode::Smooth;
            break;
        case Action::ResetStats: engine_->reset_stats(); break;
        case Action::PrintStats: std::println("{}", stats_line(settings_, engine_->stats())); break;
        default: break;
    }
    apply_settings();
    return true;
}

} // namespace nitid_app
