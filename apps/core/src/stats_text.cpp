#include "stats_text.hpp"

#include <format>

namespace nitid_app {

namespace {

std::string multiplier_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (st.frame_gen_multiplier > 0)  // the one in use (DLSS picks a whole step for "per refresh")
        return s.frame_gen_multiplier > 0 ? std::format("{}x", st.frame_gen_multiplier)
                                          : std::format("{}x (closest to the refresh rate)", st.frame_gen_multiplier);
    return s.frame_gen_multiplier > 0 ? std::format("{}x", s.frame_gen_multiplier) : "per refresh";
}

std::string upscaler_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (st.upscaler_active)
        return std::format("{}{} {:.2f} ms", nitid::upscaling_name(s), st.upscaler_mode.empty() ? "" : " (" + st.upscaler_mode + ")",
                           st.avg.upscale_ms);
    if (st.cleanup_active)
        return std::format("no upscale, {} {} {:.2f} ms", nitid::to_string(s.cleanup), nitid::to_string(s.cleanup_strength),
                           st.avg.upscale_ms);
    return std::format("upscaling off ({})", st.upscaler_note);
}

std::string enhance_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (s.enhance == nitid::Enhance::Off) return "";
    if (st.enhance_active)
        return std::format(" | {}{} {:.2f} ms (GPU {:.2f})", nitid::enhance_name(s),
                           st.enhance_before_upscale ? " (before upscaling)" : "", st.avg.enhance_ms, st.avg.enhance_gpu_ms);
    return std::format(" | {}", st.enhance_note.empty() ? "DLSS 5 not running" : st.enhance_note);
}

std::string adjust_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (!s.adjust.active()) return "";
    if (st.adjust_active) return std::format(" | {} {:.2f} ms", nitid::adjust_name(s.adjust), st.avg.adjust_ms);
    return std::format(" | picture: {}", st.adjust_note.empty() ? "not running" : st.adjust_note);
}

std::string frame_gen_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (st.frame_gen_active)
        return std::format("FG {} {}{} {:.2f} ms", nitid::frame_gen_name(s), multiplier_text(s, st),
                           st.frame_gen_stride > 1 ? std::format(" (every {} refreshes)", st.frame_gen_stride) : "",
                           st.avg.frame_gen_ms);
    return std::format("FG off ({})", st.frame_gen_note);
}

} // namespace

std::string window_title(const nitid::SourceInfo& src, const nitid::Settings& s, const nitid::Stats& st, bool paused)
{
    return std::format("Nitid - {}{}{} | {}x{} -> {}x{} | {}{} | {} | {:.0f} fps", paused ? "[paused] " : "",
                       st.speed != 1 ? std::format("[{}] ", nitid_app::speed_text(st.speed)) : "", src.name,
                       st.source_width, st.source_height, st.work_width, st.work_height, upscaler_text(s, st),
                       enhance_text(s, st) + adjust_text(s, st), frame_gen_text(s, st), st.output_fps);
}

std::string speed_text(double speed)
{
    std::string s = std::format("{:.2f}", speed);
    while (s.back() == '0') s.pop_back();
    if (s.back() == '.') s.pop_back();
    return s + "x";
}

std::string audio_text(const nitid::Stats& st)
{
    if (!st.audio_active) return "no sound";
    return std::format("A/V {:+.1f} ms (max {:.1f}), speed {:.4f}, resyncs {}, underruns {}, latency audio {:.0f} / "
                       "display {:.0f} ms",
                       st.av_sync_ms, st.av_sync_max_ms, st.audio_speed, st.audio_resyncs, st.audio_underruns,
                       st.audio_latency_ms, st.display_latency_ms);
}

std::string live_text(const nitid::Settings& s, const nitid::Stats& st)
{
    if (!st.live) return "";
    return std::format(" | live {}: {} | {:.1f} fps in, latency {:.1f} ms, dropped {}", nitid::to_string(s.live_mode),
                       st.capture_status, st.capture_fps, st.live_latency_ms, st.capture_dropped);
}

std::string stats_line(const nitid::Settings& s, const nitid::Stats& st)
{
    return std::format("t={:.1f}s | {}x{}@{:.3f} -> {}x{} (window {}x{} @ {:.0f} Hz) | {}{} | {} | out {:.1f} fps | "
                       "frames {} (generated {}) | skipped {} | late {} | missed refreshes {} | cuts {} | {}",
                       st.position_s, st.source_width, st.source_height, st.source_fps, st.work_width, st.work_height,
                       st.output_width, st.output_height, st.display_hz, upscaler_text(s, st),
                       enhance_text(s, st) + adjust_text(s, st), frame_gen_text(s, st),
                       st.output_fps, st.output_frames, st.generated_frames, st.skipped_frames, st.late_frames,
                       st.missed_refreshes, st.scene_cuts, audio_text(st)) +
           live_text(s, st);
}

std::string stats_report(const nitid::SourceInfo& src, const nitid::Settings& s, const nitid::Stats& st)
{
    std::string r;
    r += std::format("Source:   {} ({} {}x{} @ {:.3f} fps, decoder {})\n", src.name, src.codec, src.width, src.height,
                     src.fps, src.decoder);
    r += std::format("Work:     {}x{}   Output: {}x{}   Display: {:.2f} Hz\n", st.work_width, st.work_height,
                     st.output_width, st.output_height, st.display_hz);
    r += std::format("Upscale:  {}\n", upscaler_text(s, st));
    if (s.enhance != nitid::Enhance::Off) r += std::format("Enhance: {}\n", enhance_text(s, st).substr(2));
    if (s.adjust.active()) r += std::format("Picture:  {}\n", adjust_text(s, st).substr(3));
    r += std::format("FrameGen: {}   scene-cut detection {}\n", frame_gen_text(s, st), s.scene_cut_detection ? "on" : "off");
    r += std::format("Played:   {:.1f} s, {} output frames ({} generated), {} real frames shown, {} skipped, "
                     "{} scene cuts\n",
                     st.position_s, st.output_frames, st.generated_frames, st.source_frames, st.skipped_frames, st.scene_cuts);
    r += std::format("Display:  {:.1f} fps measured, {} missed refreshes, {} late frames\n", st.output_fps,
                     st.missed_refreshes, st.late_frames);
    r += std::format("Sound:    {}\n", audio_text(st));
    if (st.live)
        r += std::format("Live:     {}, {} | {:.1f} fps arriving, capture -> screen {:.1f} ms, {} dropped, decode+copy {:.2f} ms\n",
                         nitid::to_string(s.live_mode), st.capture_status, st.capture_fps, st.live_latency_ms,
                         st.capture_dropped, st.avg.decode_ms);
    r += std::format("Avg ms:   decode+convert {:.2f} | upload {:.2f} | upscale {:.2f} | frame gen {:.2f} | output {:.2f}\n",
                     st.avg.decode_ms, st.avg.upload_ms, st.avg.upscale_ms, st.avg.frame_gen_ms, st.avg.output_ms);
    if (st.avg.motion_ms > 0) r += std::format("Motion:   optical flow {:.2f} ms per source frame\n", st.avg.motion_ms);
    return r;
}

} // namespace nitid_app
