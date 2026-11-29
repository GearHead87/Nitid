// nitid: the GUI player.
//
//   nitid [options] <video file>
//
// Plays the file with AI upscaling and frame generation, with on-screen controls (F1 lists the keys).
#include "app.hpp"

#include <CLI/CLI.hpp>
#include <nitid/version.hpp>

#include <algorithm>
#include <cstdio>
#include <print>
#include <string>
#include <vector>

int main(int argc, char** argv)
{
    using namespace nitid;
    nitid_app::AppOptions o;
    std::string upscale = "high", frame_gen = "medium";
    int multiplier = 0;

    CLI::App cli{"Nitid: AI upscaling and frame generation for video (NVIDIA RTX, Linux)", "nitid"};
    cli.set_version_flag("--version", std::string(nitid::version()));
    cli.add_option("file", o.file, "Video file to play (or open one from the window, or --capture-screen)")->check(CLI::ExistingFile);
    cli.add_option("--upscale", upscale,
                   "Upscaling: VSR (AI) quality low, medium, high, ultra; dlss (or dlss-j/k/l/m for a DLSS preset); fsr; nis; off")
        ->check(CLI::IsMember({"off", "low", "medium", "high", "ultra", "dlss", "dlss-j", "dlss-k", "dlss-l", "dlss-m", "fsr", "nis"}))
        ->capture_default_str();
    cli.add_option("--frame-gen", frame_gen,
                   "Frame generation: VFX quality low, medium, high; dlss or dlss-lite (DLSS frame generation); off")
        ->check(CLI::IsMember({"off", "low", "medium", "high", "dlss", "dlss-lite"}))
        ->capture_default_str();
    std::string cleanup = "off";
    cli.add_option("--cleanup", cleanup, "Same-size VFX clean-up when not upscaling: off, denoise[-low..-ultra], deblur[-...]")
        ->check([](const std::string& v) { nitid::Settings t; return nitid::parse_cleanup(v, t) ? std::string() : "unknown clean-up " + v; })
        ->capture_default_str();
    std::string enhance = "off";
    cli.add_option("--enhance", enhance,
                   "DLSS 5 (neural rendering, runs under Proton): off, dlss5, dlss5-natural, dlss5-cinematic")
        ->check(CLI::IsMember({"off", "dlss5", "dlss5-default", "dlss5-natural", "dlss5-cinematic"}))
        ->capture_default_str();
    cli.add_option("--enhance-intensity", o.settings.dlss5_layers[0].intensity, "DLSS 5 strength (first layer), 0 to 1")
        ->check(CLI::Range(0.0f, 1.0f))
        ->capture_default_str();
    std::vector<std::string> enhance_layers;
    cli.add_option("--enhance-layer", enhance_layers,
                   "DLSS 5 layer (repeat for up to 4, each runs on the previous one's result): comma-separated key=value, keys "
                   "style (default/natural/cinematic), intensity, tone, structure (0-1), skin (0-2, auto = as structure), strength, light, colour (0-2), "
                   "e.g. style=natural,intensity=0.8 --enhance-layer style=cinematic,strength=0.5. Turns DLSS 5 on")
        ->allow_extra_args(false);
    std::string adjust = "default";
    cli.add_option("--adjust", adjust,
                   "Picture adjustments, comma-separated key=value: aa=fxaa, sharpen (0-1), brightness (-0.5-0.5), contrast, "
                   "saturation (0-2), gamma (0.2-5), temperature (-1 cool - 1 warm), lut-strength (0-1); e.g. aa=fxaa,sharpen=0.3,contrast=1.1")
        ->check([](const std::string& v) { nitid::Adjust a; return parse_adjust(v, a) ? std::string() : "can't read --adjust " + v; });
    cli.add_option("--lut", o.settings.adjust.lut, "Picture: a .cube 3D LUT file to apply (strength: --adjust lut-strength=...)")
        ->check(CLI::ExistingFile);
    std::string enhance_at = "auto";
    cli.add_option("--enhance-at", enhance_at, "DLSS 5 when upscaling: auto (after up to 1440p, before above), before, after")
        ->check(CLI::IsMember({"auto", "before", "after"}))
        ->capture_default_str();
    cli.add_option("--proton", o.proton, "DLSS 5: Proton from Steam to use (e.g. GE-Proton11-12, \"Proton 11.0\") or its folder");
    cli.add_option("--sharpness", o.settings.sharpness, "FSR / NIS sharpening, 0 to 1")
        ->check(CLI::Range(0.0f, 1.0f))
        ->capture_default_str();
    cli.add_option("--multiplier", multiplier, "Frame gen multiplier: 2..6, or 0 = one frame per display refresh (DLSS: the step closest to it)")
        ->check(CLI::Range(0, 8))
        ->capture_default_str();
    cli.add_flag("--compare", o.settings.compare, "Side by side: original (left) | Nitid (right); X toggles");
    cli.add_option("--compare-split", o.compare_split, "Where the compare line is, 0 to 1")->check(CLI::Range(0.0, 1.0));
    cli.add_flag("!--no-scene-cuts", o.settings.scene_cut_detection, "Turn off scene-cut detection");
    cli.add_flag("--fullscreen", o.fullscreen, "Start fullscreen");
    cli.add_option("--width", o.width, "Window width in pixels (with --height)");
    cli.add_option("--height", o.height, "Window height in pixels (with --width)");
    cli.add_flag("--capture-screen", o.capture_screen, "Capture the screen (the desktop asks which screen or window) instead of a file");
    cli.add_flag("--remember-capture", o.remember_capture,
                 "Screen capture: let the desktop remember the choice and skip its dialog next time (default: it asks every time)");
    cli.add_option("--pipewire", o.pipewire, "Live input from a PipeWire video node (id, name or serial) instead of a file");
    std::string live_mode = "low-latency";
    cli.add_option("--live-mode", live_mode, "Live input: low-latency (newest frame) or smooth (frame generation, ~1 frame later)")
        ->check(CLI::IsMember({"low-latency", "smooth"}))
        ->capture_default_str();
    cli.add_option("--start", o.start_s, "Start at this time in seconds");
    cli.add_flag("!--no-audio", o.open.audio, "Play without sound");
    cli.add_option("--volume", o.volume, "Volume, 0 to 2 (1 = as recorded)")->check(CLI::Range(0.0, 2.0))->capture_default_str();
    cli.add_option("--audio-delay", o.audio_delay_ms, "Move the sound against the picture, in ms (+ = later)");
    cli.add_flag("--loop", o.open.loop, "Play again from the start at the end");
    cli.add_flag("--exit-at-end", o.exit_at_end, "Quit when the video ends (default: stay on the last frame)");
    std::string ui = "auto";
    cli.add_option("--ui", ui, "On-screen controls: on, off, auto (off when --capture-at is used)")
        ->check(CLI::IsMember({"on", "off", "auto"}));
    cli.add_option("--test-panel", o.test_panels, "Tests: open panels at start (settings, stats, help)")
        ->check(CLI::IsMember({"settings", "stats", "help"}));
    cli.add_flag("!--sw-decode", o.open.hw_decode, "Decode in software instead of NVDEC");
    cli.add_option("--source-step", o.open.source_step,
                   "Use only every Nth frame of the file (tests: frame gen rebuilds the dropped ones)")
        ->check(CLI::Range(1, 16));
    cli.add_option("--quit-after", o.quit_after_s, "Close after this many seconds and print a report (for tests)");
    cli.add_flag("--stats", o.print_stats, "Print a stats line every second");
    cli.add_flag("--validation", o.validation, "Enable Vulkan validation layers");
    cli.add_option("--capture-at", o.capture_at, "Save the window image at these playback times in seconds, then quit (tests)")
        ->expected(1, -1);
    std::vector<std::string> test_seeks;
    cli.add_option("--test-seek", test_seeks, "Tests: seek while playing, AT:TO = after AT s of the run, go to TO s")
        ->expected(1, -1);
    std::vector<std::string> test_keys;
    cli.add_option("--test-key", test_keys, "Tests: press a key while playing, AT:KEY = after AT s of the run (SDL key name)")
        ->expected(1, -1);
    std::vector<std::string> test_pauses;
    cli.add_option("--test-pause", test_pauses, "Tests: pause while playing, AT:LEN = after AT s of the run, for LEN s")
        ->expected(1, -1);
    cli.add_option("--capture-prefix", o.capture_prefix, "File name prefix for --capture-at images");
    CLI11_PARSE(cli, argc, argv);

    o.ui = ui == "on" ? 1 : ui == "off" ? 0 : -1;
    parse_upscaling(upscale, o.settings);  // names already checked by CLI11
    parse_frame_gen(frame_gen, o.settings);
    parse_cleanup(cleanup, o.settings);
    parse_enhance(enhance, o.settings);
    parse_adjust(adjust, o.settings.adjust);  // checked above; keeps --lut
    if (std::string err; !enhance_layers.empty() && !set_dlss5_layers(enhance_layers, o.settings, &err)) {
        std::println(stderr, "nitid: {}", err);
        return 2;
    }
    o.settings.dlss5_placement = enhance_at == "before" ? Dlss5Placement::BeforeUpscale
                                 : enhance_at == "after" ? Dlss5Placement::AfterUpscale
                                                         : Dlss5Placement::Auto;
    o.settings.live_mode = live_mode == "smooth" ? nitid::LiveMode::Smooth : nitid::LiveMode::LowLatency;
    o.settings.frame_gen_multiplier = multiplier;

    std::sort(o.capture_at.begin(), o.capture_at.end());
    for (const auto& t : test_seeks) {
        double at = 0, to = 0;
        if (std::sscanf(t.c_str(), "%lf:%lf", &at, &to) != 2) {
            std::println(stderr, "--test-seek wants AT:TO, got {}", t);
            return 2;
        }
        o.test_seeks.emplace_back(at, to);
    }
    std::sort(o.test_seeks.begin(), o.test_seeks.end());
    for (const auto& t : test_pauses) {
        double at = 0, len = 0;
        if (std::sscanf(t.c_str(), "%lf:%lf", &at, &len) != 2) {
            std::println(stderr, "--test-pause wants AT:LEN, got {}", t);
            return 2;
        }
        o.test_pauses.emplace_back(at, len);
    }
    std::sort(o.test_pauses.begin(), o.test_pauses.end());
    for (const auto& t : test_keys) {
        auto colon = t.find(':');
        if (colon == std::string::npos) {
            std::println(stderr, "--test-key wants AT:KEY, got {}", t);
            return 2;
        }
        o.test_keys.emplace_back(std::stod(t.substr(0, colon)), t.substr(colon + 1));
    }
    std::sort(o.test_keys.begin(), o.test_keys.end());
    try {
        nitid_app::App app(std::move(o));
        return app.run();
    } catch (const nitid::Error& e) {
        std::println(stderr, "nitid: {}", e.what());
        return 1;
    }
}
