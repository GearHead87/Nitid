#include "app_options.hpp"

#include "key_bindings.hpp"
#include "settings_options.hpp"

#include <CLI/CLI.hpp>
#include <nitid/version.hpp>

#include <algorithm>
#include <cstdio>
#include <print>

namespace nitid_app {

int parse_app_options(int argc, char** argv, std::string_view app_name, AppOptions& o)
{
    CLI::App cli{"Nitid: AI upscaling and frame generation for video (NVIDIA RTX, Linux)", std::string(app_name)};
    cli.set_version_flag("--version", std::string(nitid::version()));
    cli.add_option("files", o.files,
                   "Video files or folders to play, in order (one file: the other videos in its folder follow it). Or open one from the "
                   "window, or --capture-screen");  // a missing file: the window says it can't be opened
    cli.add_flag("!--no-folder", o.folder_playlist, "Play only the files given, not the other videos in the file's folder");
    cli.add_flag("!--no-next", o.auto_next, "Stop at the end of each file instead of playing the next one (F8: next file)");
    cli.add_flag("!--no-mpris", o.mpris, "Don't show Nitid in the desktop's media controls (MPRIS: media widget, lock screen, headphone buttons)");
    // Two plain flags: CLI11 sets a "--x{1},--no-x{0}" flag's variable even when neither is given.
    bool resume_on = false, resume_off = false;
    auto* resume_flag = cli.add_flag("--resume", resume_on, "Continue each file where it was left (default: yes, but off in test runs)");
    cli.add_flag("--no-resume", resume_off, "Start every file from the beginning (and don't remember where files were left)")
        ->excludes(resume_flag);
    cli.add_option("--audio-track", o.audio_track, "Sound track: a number (1 = the first in the list) or a language (en, ja ...); A switches");
    nitid_apps::SettingsOptions settings_opts;
    settings_opts.add(cli, nitid::Settings{});  // the player's defaults: VSR high, VFX frame gen medium per refresh
    cli.add_option("--proton", o.proton, "DLSS 5: Proton from Steam to use (e.g. GE-Proton11-12, \"Proton 11.0\") or its folder");
    cli.add_flag("--compare", o.settings.compare, "Side by side: original (left) | Nitid (right); X toggles");
    cli.add_option("--compare-split", o.compare_split, "Where the compare line is, 0 to 1")->check(CLI::Range(0.0, 1.0));
    cli.add_flag("--fullscreen", o.fullscreen, "Start fullscreen");
    cli.add_option("--width", o.width, "Window width in pixels (with --height)");
    cli.add_option("--height", o.height, "Window height in pixels (with --width)");
    cli.add_flag("--capture-screen", o.capture_screen, "Capture the screen (the desktop asks which screen or window) instead of a file");
    cli.add_flag("--remember-capture", o.remember_capture,
                 "Screen capture: let the desktop remember the choice and skip its dialog next time (default: it asks every time)");
    cli.add_option("--record", o.record_file, "Record from the start into this file (.mkv / .mp4 / .mov); F9 starts / stops recording");
    cli.add_option("--record-dir", o.record_dir, "Folder for recordings started with F9 (default: ~/Videos/Nitid)");
    std::string record_codec = "hevc";
    cli.add_option("--record-codec", record_codec, "Recording codec: hevc, h264, av1")
        ->check([](const std::string& v) {
            nitid::VideoCodec c;
            return nitid::parse_video_codec(v, c) ? std::string() : "unknown codec " + v;
        })
        ->capture_default_str();
    cli.add_option("--record-quality", o.record_quality, "Recording quality (NVENC CQ, lower = better), 1-51")
        ->check(CLI::Range(1, 63))
        ->capture_default_str();
    auto* cam = cli.add_option("--camera", o.camera_device,
                               "Virtual camera from the start: send the picture to this v4l2loopback device (\"\" = the first one); F10 "
                               "turns it on / off")
                    ->expected(0, 1);
    std::string camera_size = "1920x1080";
    cli.add_option("--camera-size", camera_size, "Virtual camera size WxH (the picture is scaled to fit)")->capture_default_str();
    cli.add_option("--sub", o.sub_files, "Subtitle file(s) to load with the video (.srt .ass .ssa .vtt .sub .sup .idx)")
        ->expected(1, -1);
    cli.add_option("--sub-track", o.sub_track,
                   "Subtitle track: off, a number (1 = the first in the list), or a language (en, bn ...); default: by --sub-lang");
    auto* sub_lang = cli.add_option("--sub-lang", o.sub_langs, "Preferred subtitle languages, in order (e.g. en,bn); default: subtitles.conf")
                         ->delimiter(',');
    auto* sub_delay = cli.add_option("--sub-delay", o.sub_delay_ms, "Subtitle delay in ms (+ = later)");
    cli.add_option("--sub-style", o.sub_style, "Subtitle style, KEY=VALUE as in subtitles.conf (size=60, colour=FFFF00FF, font=...)")
        ->expected(1, -1);
    cli.add_option("--pipewire", o.pipewire, "Live input from a PipeWire video node (id, name or serial) instead of a file");
    cli.add_option("--start", o.start_s, "Start at this time in seconds");
    cli.add_flag("!--no-audio", o.open.audio, "Play without sound");
    cli.add_option("--speed", o.speed, "Playback speed, 0.25 to 4 (the sound keeps its pitch); keys 8 / 9, Backspace = 1")
        ->check(CLI::Range(0.25, 4.0))
        ->capture_default_str();
    cli.add_option("--volume", o.volume, "Volume, 0 to 2 (1 = as recorded)")->check(CLI::Range(0.0, 2.0))->capture_default_str();
    cli.add_option("--audio-delay", o.audio_delay_ms, "Move the sound against the picture, in ms (+ = later)");
    cli.add_flag("--loop", o.open.loop, "Play again from the start at the end");
    cli.add_flag("--exit-at-end", o.exit_at_end, "Quit when the video ends (default: stay on the last frame)");
    std::string ui = "auto";
    cli.add_option("--ui", ui, "On-screen controls: on, off, auto (off when --capture-at is used)")
        ->check(CLI::IsMember({"on", "off", "auto"}));
    cli.add_option("--test-panel", o.test_panels, "Tests: open panels at start (settings, subtitles, stats, help, playlist)")
        ->check(CLI::IsMember({"settings", "subtitles", "stats", "help", "playlist"}));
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
    bool print_keys = false;
    cli.add_flag("--keys", print_keys, "Print the keys in use (defaults + keys.conf) in keys.conf form, and exit");
    CLI11_PARSE(cli, argc, argv);
    if (print_keys) {
        KeyMap keys;
        for (const auto& w : keys.load(KeyMap::default_path())) std::println(stderr, "keys: {}", w);
        std::print("{}", keys.to_text());
        return 0;
    }

    o.ui = ui == "on" ? 1 : ui == "off" ? 0 : -1;
    o.resume = resume_on ? 1 : resume_off ? 0 : -1;
    o.sub_langs_given = sub_lang->count() > 0;
    o.sub_delay_given = sub_delay->count() > 0;
    {
        const bool compare = o.settings.compare;
        if (std::string err = settings_opts.build(o.settings); !err.empty()) {
            std::println(stderr, "{}: {}", app_name, err);
            return 2;
        }
        o.settings.compare = compare;
    }

    nitid::parse_video_codec(record_codec, o.record_codec);
    o.camera_start = cam->count() > 0;
    if (std::sscanf(camera_size.c_str(), "%ux%u", &o.camera_w, &o.camera_h) != 2) {
        std::println(stderr, "--camera-size must look like 1920x1080");
        return 2;
    }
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
    return -1;
}

} // namespace nitid_app
