// nitid-cli export: renders a video file through Nitid (upscaling, DLSS 5, picture adjustments, frame generation) as
// fast as the GPU allows and encodes it with NVENC; the sound of the exported part is copied.
//
//   nitid-cli export in.mp4 -o out.mkv [--upscale ultra] [--frame-gen high --multiplier 2] [--preset NAME]
//                    [--size 3840x2160] [--start 30 --duration 60] [--codec hevc|h264|av1] [--quality 23 | --bitrate 20000]
//                    [--sub FILE | --sub-track N|LANG] [--sub-style KEY=VALUE ...] [--sub-delay MS] [--audio-track N|LANG]
#include "commands/commands.hpp"
#include "settings_options.hpp"

#include <nitid/nitid.hpp>

#include <chrono>
#include <cmath>
#include <cstdio>
#include <format>
#include <memory>
#include <print>

namespace nitid_cli {

namespace {

struct ExportOptions {
    std::string file, output;
    nitid_apps::SettingsOptions settings;
    std::string size;
    double scale = 1.0;
    double start = 0, duration = 0;
    long frames = 0;
    std::string codec = "hevc";
    int quality = 23;
    int bitrate = 0;
    bool no_audio = false;
    bool hw_decode = true;
    bool quiet = false;
    std::string proton;
    // Subtitles burnt in (0.11): a file, or one of the video's tracks; the look from subtitles.conf + --sub-style.
    std::string sub_file, sub_track;
    std::vector<std::string> sub_style;
    double sub_delay_ms = 0;
    bool sub_delay_given = false;
    std::string audio_track;  // 0.13: the sound track copied (a number from 1, or a language)
};

std::string clock_text(double s)
{
    if (!std::isfinite(s) || s < 0) return "?";
    const int t = int(s + 0.5);
    return t >= 3600 ? std::format("{}:{:02}:{:02}", t / 3600, t / 60 % 60, t % 60) : std::format("{}:{:02}", t / 60, t % 60);
}

int run(const ExportOptions& o)
{
    nitid::Settings s;
    if (std::string err = o.settings.build(s); !err.empty()) {
        std::println(stderr, "nitid-cli export: {}", err);
        return 2;
    }
    nitid::RecordOptions ro;
    ro.path = o.output;
    ro.quality = o.quality;
    ro.bitrate_kbps = o.bitrate;
    ro.audio = !o.no_audio;
    nitid::parse_video_codec(o.codec, ro.codec);  // (checked while parsing)

    nitid::EngineOptions eo;
    eo.proton = o.proton;
    auto engine = nitid::Engine::create(eo);
    engine->set_settings(s);
    nitid::OpenOptions oo;
    oo.hw_decode = o.hw_decode;
    const auto src = engine->open_file(o.file, oo);
    uint32_t bw = uint32_t(src.width * o.scale + 0.5), bh = uint32_t(src.height * o.scale + 0.5);
    if (!o.size.empty() && std::sscanf(o.size.c_str(), "%ux%u", &bw, &bh) != 2) {
        std::println(stderr, "--size must look like 3840x2160");
        return 2;
    }
    engine->set_headless_output(bw, bh);
    if (!o.audio_track.empty() && !o.no_audio) {
        const auto tracks = engine->audio_tracks();
        int id = -1;
        if (o.audio_track.find_first_not_of("0123456789") == std::string::npos) {
            const size_t n = std::stoul(o.audio_track);
            if (n >= 1 && n <= tracks.size()) id = tracks[n - 1].id;
        } else {
            for (const auto& t : tracks)
                if (id < 0 && nitid::language_matches(t.language, o.audio_track)) id = t.id;
        }
        if (id < 0) {
            std::println(stderr, "nitid-cli export: no sound track {} (the file has {})", o.audio_track, tracks.size());
            return 2;
        }
        engine->select_audio_track(id);
        for (const auto& t : tracks)
            if (t.id == id) std::println("Sound track {}", nitid::audio_track_label(t));
    }
    if (!o.sub_file.empty() || !o.sub_track.empty()) {
        nitid::SubtitleStyle ss;
        std::vector<std::string> langs;
        nitid::load_subtitle_style(ss, langs);
        std::string text;
        for (const auto& kv : o.sub_style) text += kv + "\n";
        nitid::parse_subtitle_style(text, ss, langs);
        if (o.sub_delay_given) ss.delay_s = o.sub_delay_ms / 1000;
        ss.visible = true;
        engine->set_subtitle_style(ss);
        int id = -1;
        if (!o.sub_file.empty()) {
            try {
                id = engine->load_subtitle_file(o.sub_file);
            } catch (const nitid::Error& e) {
                std::println(stderr, "nitid-cli export: {}", e.what());
                return 2;
            }
        } else {
            const auto tracks = engine->subtitle_tracks();
            if (o.sub_track.find_first_not_of("0123456789") == std::string::npos) {
                const size_t n = std::stoul(o.sub_track);
                if (n >= 1 && n <= tracks.size()) id = tracks[n - 1].id;
            } else {
                for (const auto& t : tracks)
                    if (id < 0 && nitid::language_matches(t.language, o.sub_track)) id = t.id;
            }
            if (id < 0) {
                std::println(stderr, "nitid-cli export: no subtitle track {} (the file has {})", o.sub_track, tracks.size());
                return 2;
            }
        }
        engine->select_subtitle(id);
        for (const auto& t : engine->subtitle_tracks())
            if (t.id == id) std::println("Subtitles {} (burnt in)", nitid::subtitle_track_label(t));
    }
    if (o.start > 0) engine->seek(o.start);
    if (s.enhance != nitid::Enhance::Off) {
        if (!engine->capabilities().dlss5) std::println("DLSS 5    not available: {}", engine->capabilities().dlss5_error);
        else if (!engine->wait_for_effects()) std::println("DLSS 5    not running: {}", engine->stats().enhance_note);
    }
    const double fps = engine->headless_fps();
    const double src_left = (src.duration_s > 0 ? src.duration_s : 0) - o.start;
    const double length = o.duration > 0 ? (src_left > 0 ? std::min(o.duration, src_left) : o.duration) : src_left;
    long total = o.frames > 0 ? o.frames : length > 0 ? long(std::floor(length * fps + 1e-6)) : 0;

    std::println("Input     {} ({} {}x{} @ {:.3f} fps, {})", src.name, src.codec, src.width, src.height, src.fps, clock_text(src.duration_s));
    std::println("Output    {} : {} {}x{} @ {:.3f} fps, {}", o.output, nitid::to_string(ro.codec), engine->headless_width(),
                 engine->headless_height(), fps, ro.bitrate_kbps > 0 ? std::format("{} kb/s", ro.bitrate_kbps) : std::format("quality {}", ro.quality));
    std::println("Settings  upscaling {}, enhance {}, picture {}, frame gen {}", nitid::upscaling_name(s), nitid::enhance_name(s),
                 nitid::adjust_name(s.adjust), nitid::frame_gen_name(s));
    engine->start_recording(ro);

    using clk = std::chrono::steady_clock;
    const auto t0 = clk::now();
    auto t_print = t0;
    long n = 0;
    while ((total <= 0 || n < total) && engine->render_headless()) {
        ++n;
        if (!o.quiet && clk::now() - t_print > std::chrono::milliseconds(500)) {
            t_print = clk::now();
            const double el = std::chrono::duration<double>(t_print - t0).count();
            const double rate = n / std::max(el, 1e-6);
            std::print("\r{} / {} frames, {:.1f} fps ({:.2f}x real time), {} left   ", n, total > 0 ? std::to_string(total) : "?", rate,
                       rate / fps, total > 0 ? clock_text((total - n) / rate) : "?");
            std::fflush(stdout);
        }
    }
    const auto r = engine->stop_recording();
    const double el = std::chrono::duration<double>(clk::now() - t0).count();
    const auto st = engine->stats();
    if (!o.quiet) std::println("");
    std::println("");
    std::println("| Item | Value |");
    std::println("|---|---|");
    std::println("| File | {} ({:.1f} MB, {:.0f} kb/s) |", r.path, double(r.bytes) / 1e6, r.duration_s > 0 ? double(r.bytes) * 8 / 1000 / r.duration_s : 0);
    std::println("| Video | {} frames, {} ({:.2f} s) |", r.frames, clock_text(r.duration_s), r.duration_s);
    std::println("| Sound | {} |", r.audio);
    std::println("| Upscaling | {} |", st.upscaler_active ? nitid::upscaling_name(s) : "off (" + st.upscaler_note + ")");
    if (s.enhance != nitid::Enhance::Off) std::println("| Enhance | {} |", st.enhance_active ? nitid::enhance_name(s) : "not running (" + st.enhance_note + ")");
    if (s.adjust.active()) std::println("| Picture | {} |", st.adjust_active ? nitid::adjust_name(s.adjust) : "not running");
    std::println("| Frame generation | {} |", st.frame_gen_active ? nitid::frame_gen_name(s) : "off");
    std::println("| Time | {:.1f} s, {:.1f} fps ({:.2f}x real time) |", el, r.frames / std::max(el, 1e-6), r.frames / std::max(el, 1e-6) / fps);
    return 0;
}

} // namespace

Runner add_export_command(CLI::App& app)
{
    auto o = std::make_shared<ExportOptions>();
    auto* cmd = app.add_subcommand("export", "Render a video through Nitid and save it (NVENC), with the sound of that part");
    cmd->add_option("file", o->file, "Video file")->required()->check(CLI::ExistingFile);
    cmd->add_option("--output,-o", o->output, "Output file: .mkv, .mp4 or .mov")->required();
    nitid::Settings base;  // export defaults: VSR high, no frame generation (keeps the source's frame rate)
    base.frame_gen = nitid::FrameGen::Off;
    base.frame_gen_multiplier = 2;
    o->settings.add(*cmd, base);
    cmd->add_option("--size", o->size, "Output box WxH (the video is upscaled to fit it)");
    cmd->add_option("--scale", o->scale, "Output box = source size x this (when --size is not given)")->capture_default_str();
    cmd->add_option("--start", o->start, "Start at this time in seconds");
    cmd->add_option("--duration", o->duration, "Export this many seconds (default: to the end)");
    cmd->add_option("--frames", o->frames, "Export this many output frames");
    cmd->add_option("--codec", o->codec, "Video codec: hevc, h264, av1 (NVENC; av1 needs RTX 40 / 50)")
        ->check([](const std::string& v) {
            nitid::VideoCodec c;
            return nitid::parse_video_codec(v, c) ? std::string() : "unknown codec " + v;
        })
        ->capture_default_str();
    cmd->add_option("--quality", o->quality, "Constant quality, lower = better and bigger (h264 / hevc 1-51, av1 1-63)")
        ->check(CLI::Range(1, 63))
        ->capture_default_str();
    cmd->add_option("--bitrate", o->bitrate, "Average bitrate in kb/s instead of constant quality")->check(CLI::Range(100, 500000));
    cmd->add_flag("--no-audio", o->no_audio, "Leave the sound out");
    cmd->add_option("--audio-track", o->audio_track, "The sound track to copy: a number (1 = the first) or a language (default: the file's)");
    cmd->add_flag("!--sw-decode", o->hw_decode, "Decode in software instead of NVDEC");
    cmd->add_flag("--quiet,-q", o->quiet, "No progress line");
    cmd->add_option("--sub", o->sub_file, "Burn in this subtitle file (.srt .ass .ssa .vtt .sub .sup .idx)");
    cmd->add_option("--sub-track", o->sub_track, "Burn in one of the video's subtitle tracks: a number (1 = the first) or a language");
    cmd->add_option("--sub-style", o->sub_style, "Subtitle look, KEY=VALUE as in subtitles.conf (size=60, colour=FFFF00FF ...)")
        ->expected(1, -1);
    cmd->add_option("--sub-delay", o->sub_delay_ms, "Subtitle delay in ms (+ = later)")->each([o](const std::string&) { o->sub_delay_given = true; });
    cmd->add_option("--proton", o->proton, "DLSS 5: Proton from Steam (e.g. GE-Proton11-12) or its folder");
    return [cmd, o]() -> int { return *cmd ? run(*o) : -1; };
}

} // namespace nitid_cli
