#include "player.hpp"

#include "playlist.hpp"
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
    size_t w = 0;
    for (const auto& a : actions()) w = std::max(w, keys.keys_text(a.action).size());
    for (const auto& a : actions())
        if (auto k = keys.keys_text(a.action); !k.empty()) std::println("  {:<{}} {}", k, w, a.help);
}

std::string size_text(std::uint64_t bytes) { return std::format("{:.1f} MB", double(bytes) / 1e6); }

std::string clock_text(double s)
{
    const int t = int(std::max(0.0, s));
    if (t >= 3600) return std::format("{}:{:02}:{:02}", t / 3600, t / 60 % 60, t % 60);
    return std::format("{}:{:02}", t / 60, t % 60);
}

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

bool subtitle_ext(const std::filesystem::path& p)
{
    const std::string e = lower(p.extension().string());
    return e == ".srt" || e == ".ass" || e == ".ssa" || e == ".vtt" || e == ".sub" || e == ".sup" || e == ".idx";
}

// Subtitle files that belong to a video: next to it with the same name at the start ("Movie.srt", "Movie.en.srt"),
// and everything in a Subs / Subtitles folder beside it. A VobSub .sub is skipped when its .idx is there.
std::vector<std::string> find_subtitle_files(const std::string& video)
{
    namespace fs = std::filesystem;
    const fs::path v(video);
    const std::string stem = lower(v.stem().string());
    std::vector<fs::path> found;
    std::error_code ec;
    auto scan = [&](const fs::path& dir, bool any_name) {
        for (const auto& e : fs::directory_iterator(dir, ec)) {
            if (!e.is_regular_file(ec) || !subtitle_ext(e.path())) continue;
            const std::string name = lower(e.path().stem().string());
            if (any_name || name == stem || name.starts_with(stem + ".") || name.starts_with(stem + "_")) found.push_back(e.path());
            if (found.size() >= 40) return;
        }
    };
    const fs::path dir = v.has_parent_path() ? v.parent_path() : fs::path(".");
    scan(dir, false);
    for (const auto& e : fs::directory_iterator(dir, ec)) {
        const std::string n = lower(e.path().filename().string());
        if (e.is_directory(ec) && (n == "subs" || n == "subtitles" || n == "sub")) scan(e.path(), true);
    }
    std::sort(found.begin(), found.end());
    std::vector<std::string> out;
    for (const auto& f : found) {
        if (lower(f.extension().string()) == ".sub") {
            fs::path idx = f;
            idx.replace_extension(".idx");
            if (fs::exists(idx, ec) || fs::exists(idx.replace_extension(".IDX"), ec)) continue;
        }
        out.push_back(f.string());
    }
    return out;
}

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

Player::Player(AppOptions options, Hooks hooks) : opts_(std::move(options)), hooks_(std::move(hooks)), settings_(opts_.settings)
{
    nitid::load_subtitle_style(sub_style_, sub_langs_);
    if (!opts_.sub_style.empty()) {
        std::string text;
        for (const auto& kv : opts_.sub_style) text += kv + "\n";
        std::vector<std::string> langs = sub_langs_;
        nitid::parse_subtitle_style(text, sub_style_, langs);
    }
    if (opts_.sub_langs_given) sub_langs_ = opts_.sub_langs;
    if (opts_.sub_delay_given) sub_style_.delay_s = opts_.sub_delay_ms / 1000;
    // Test runs (scripted keys, captures, a time limit) start every file at 0 unless --resume says otherwise.
    const bool test_run = !opts_.capture_at.empty() || opts_.quit_after_s > 0 || !opts_.test_seeks.empty() || !opts_.test_keys.empty() ||
                          !opts_.test_pauses.empty() || opts_.exit_at_end;
    resume_on_ = opts_.resume >= 0 ? opts_.resume == 1 : !test_run;
    if (!opts_.audio_track.empty() && opts_.audio_track.find_first_not_of("0123456789") != std::string::npos)
        audio_lang_ = opts_.audio_track;  // a language: for every file
}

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
    engine_->set_subtitle_style(sub_style_);
    engine_->set_speed(opts_.speed);
}

const std::vector<double>& Player::speed_steps()
{
    static const std::vector<double> steps = {0.25, 0.5, 0.75, 1, 1.25, 1.5, 1.75, 2, 3, 4};
    return steps;
}

void Player::set_speed(double speed)
{
    if (has_source_ && source_.live) {
        notice("live input plays at normal speed");
        return;
    }
    speed = std::clamp(speed, 0.25, 4.0);
    if (speed == engine_->speed()) return;
    engine_->set_speed(speed);
    std::println("Speed {}", speed_text(speed));
    notice("speed " + speed_text(speed) + (speed == 1 ? "" : " (Backspace: normal)"));
    title_changed();
}

void Player::step_speed(int dir)
{
    const auto& s = speed_steps();
    const double cur = engine_->speed();
    double next = cur;
    if (dir > 0) {
        for (double v : s)
            if (v > cur + 1e-9) {
                next = v;
                break;
            }
    } else {
        for (auto it = s.rbegin(); it != s.rend(); ++it)
            if (*it < cur - 1e-9) {
                next = *it;
                break;
            }
    }
    set_speed(next);
}

void Player::enable_mpris(std::string identity, std::string desktop_entry)
{
    mpris_identity_ = std::move(identity);
    mpris_desktop_ = std::move(desktop_entry);
}

void Player::start()
{
    namespace fs = std::filesystem;
    std::error_code ec;
    if (opts_.mpris && !mpris_identity_.empty()) {
        auto m = std::make_unique<Mpris>(mpris_identity_, mpris_desktop_);
        if (std::string why; m->start(&why)) mpris_ = std::move(m);
        else std::println("Media controls (MPRIS): unavailable: {}", why);
    }
    if (opts_.capture_screen) {
        open_live("");
    } else if (!opts_.pipewire.empty()) {
        open_live(opts_.pipewire);
    } else if (!opts_.files.empty()) {
        int index = 0;
        if (opts_.files.size() == 1 && !fs::is_directory(opts_.files[0], ec)) {
            // One file: its folder's videos, from it on.
            const std::string& file = opts_.files[0];
            if (opts_.folder_playlist) playlist_ = folder_videos(fs::path(file).has_parent_path() ? fs::path(file).parent_path().string() : ".");
            const auto it = std::find_if(playlist_.begin(), playlist_.end(), [&](const std::string& f) { return same_file(f, file); });
            if (it == playlist_.end()) playlist_ = {file};
            else index = int(it - playlist_.begin());
        } else {
            playlist_ = expand_paths(opts_.files);
            playlist_from_args_ = true;
        }
        if (playlist_.empty()) {
            error_ = "no video files in " + opts_.files[0];
            std::println(stderr, "nitid: {}", error_);
        } else if (print_playlist(index), play_index(index) && opts_.start_s > 0) {
            engine_->seek(opts_.start_s);
        }
    }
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
    namespace fs = std::filesystem;
    for (size_t i = 0; i < playlist_.size(); ++i)
        if (same_file(playlist_[i], path)) return play_index(int(i));
    // Another file: its folder becomes the playlist.
    std::vector<std::string> list;
    if (opts_.folder_playlist && is_video_file(path))
        list = folder_videos(fs::path(path).has_parent_path() ? fs::path(path).parent_path().string() : ".");
    auto it = std::find_if(list.begin(), list.end(), [&](const std::string& f) { return same_file(f, path); });
    if (it == list.end()) list = {path}, it = list.begin();
    const int index = int(it - list.begin());
    playlist_ = std::move(list);
    playlist_from_args_ = false;
    print_playlist(index);
    return play_index(index);
}

void Player::print_playlist(int index) const
{
    if (playlist_.size() < 2) return;
    std::println("Playlist: {} files", playlist_.size());
    for (size_t i = 0; i < playlist_.size() && i < 40; ++i)
        std::println("  {}{} {}", int(i) == index ? "*" : " ", i + 1, std::filesystem::path(playlist_[i]).filename().string());
    if (playlist_.size() > 40) std::println("  ... and {} more", playlist_.size() - 40);
}

bool Player::open_files(const std::vector<std::string>& paths)
{
    if (paths.size() == 1) return open_file(paths[0]);
    std::vector<std::string> list;
    for (auto& f : expand_paths(paths))
        if (is_video_file(f)) list.push_back(std::move(f));
    if (list.empty()) list = paths;  // let open_path say what is wrong
    playlist_ = std::move(list);
    playlist_from_args_ = true;
    print_playlist(0);
    notice(std::format("playlist: {} files", playlist_.size()));
    return play_index(0);
}

bool Player::play_index(int index)
{
    if (index < 0 || index >= int(playlist_.size())) return false;
    playlist_index_ = index;
    return open_path(playlist_[size_t(index)]);
}

void Player::step_file(int dir)
{
    if (playlist_.size() < 2) {
        std::println("No other files in the playlist");
        notice("no other files in the playlist (open one, or drop several on the window)");
        return;
    }
    const int next = playlist_index_ + dir;
    if (next < 0 || next >= int(playlist_.size())) {
        const char* text = dir > 0 ? "this is the last file in the playlist" : "this is the first file in the playlist";
        std::println("Playlist: {}", text);
        notice(text);
        return;
    }
    if (play_index(next))
        notice(std::format("{} ({}/{})", std::filesystem::path(playlist_[size_t(next)]).filename().string(), next + 1, playlist_.size()));
}

bool Player::open_path(const std::string& path)
{
    save_position();  // where the file being left was
    const bool first = first_open_;
    try {
        source_ = engine_->open_file(path, opts_.open);
    } catch (const nitid::Error& e) {
        error_ = e.what();
        has_source_ = false;
        open_path_.clear();
        std::println(stderr, "nitid: {}", error_);
        media_changed();
        title_changed();
        return false;
    }
    has_source_ = true;
    ended_ = false;
    error_.clear();
    open_path_ = path;
    ++track_seq_;
    mpris_last_pos_ = -1;
    saved_position_ = -1;
    t_resume_saved_ = clock_type::now();
    std::println("Opened {} ({} {}x{} @ {:.3f} fps, {})", source_.name, source_.codec, source_.width, source_.height,
                 source_.fps, source_.decoder);
    if (playlist_.size() > 1) std::println("Playlist: {} / {}", playlist_index_ + 1, playlist_.size());
    choose_audio_track(first);
    std::println("Sound: {}", source_.audio);
    open_subtitles(path, first);
    first_open_ = false;
    if (const auto ch = engine_->chapters(); !ch.empty()) std::println("Chapters: {}", ch.size());
    resume_position(first);
    if (hooks_.file_opened) hooks_.file_opened(source_);
    media_changed();
    title_changed();
    return true;
}

void Player::media_changed()
{
    ++media_version_;
    if (hooks_.media_changed) hooks_.media_changed();
}

// --- Resume (0.13) ----------------------------------------------------------------------------------------------------

void Player::resume_position(bool first)
{
    if (!resume_on_ || (first && opts_.start_s > 0)) return;
    const auto pos = resume_.position(open_path_);
    if (!pos) return;
    engine_->seek(*pos);
    saved_position_ = *pos;
    std::println("Resuming at {} (Home: from the start)", clock_text(*pos));
    notice(std::format("resuming at {} (Home: from the start)", clock_text(*pos)));
}

void Player::save_position()
{
    if (!resume_on_ || open_path_.empty() || !has_source_ || source_.live) return;
    t_resume_saved_ = clock_type::now();
    const double pos = engine_->position();
    if (std::abs(pos - saved_position_) < 0.5) return;  // nothing new
    saved_position_ = pos;
    resume_.remember(open_path_, pos, source_.duration_s);
}

// --- Sound tracks (0.13) ----------------------------------------------------------------------------------------------

void Player::choose_audio_track(bool first)
{
    const auto tracks = engine_->audio_tracks();
    if (tracks.empty()) return;
    auto by_language = [&](const std::string& lang) {
        for (const auto& t : tracks)
            if (t.is_default && nitid::language_matches(t.language, lang)) return t.id;
        for (const auto& t : tracks)
            if (nitid::language_matches(t.language, lang)) return t.id;
        return -1;
    };
    const std::string want = first ? opts_.audio_track : std::string();
    int id = -1;
    if (!want.empty() && want.find_first_not_of("0123456789") == std::string::npos) {
        const size_t n = std::stoul(want);
        if (n >= 1 && n <= tracks.size()) id = tracks[n - 1].id;
        else std::println(stderr, "--audio-track {}: there are {} sound tracks", want, tracks.size());
    } else if (!audio_lang_.empty()) {
        id = by_language(audio_lang_);
        if (id < 0 && !want.empty()) std::println(stderr, "--audio-track {}: no sound track in that language", want);
    }
    if (id >= 0 && id != engine_->audio_track()) {
        try {
            engine_->select_audio_track(id);
            source_ = engine_->source_info();
        } catch (const nitid::Error& e) {
            std::println(stderr, "{}", e.what());
        }
    }
    if (tracks.size() > 1) {
        std::println("Sound tracks: {}", tracks.size());
        for (size_t i = 0; i < tracks.size(); ++i)
            std::println("  {}{} {}", tracks[i].id == engine_->audio_track() ? "*" : " ", i + 1, nitid::audio_track_label(tracks[i]));
    }
}

void Player::select_audio_track(int id)
{
    if (!has_source_ || source_.live) {
        notice("sound tracks need a video file");
        return;
    }
    try {
        engine_->select_audio_track(id);
    } catch (const nitid::Error& e) {
        std::println(stderr, "{}", e.what());
        notice(e.what());
        return;
    }
    source_ = engine_->source_info();
    const auto tracks = engine_->audio_tracks();
    for (size_t i = 0; i < tracks.size(); ++i) {
        if (tracks[i].id != id) continue;
        if (!tracks[i].language.empty()) audio_lang_ = tracks[i].language;  // the next files in the playlist too
        const std::string label = nitid::audio_track_label(tracks[i]);
        std::println("Sound track: {}", label);
        notice(std::format("sound: {} ({}/{})", label, i + 1, tracks.size()));
    }
    media_changed();
    title_changed();
}

void Player::cycle_audio_track()
{
    const auto tracks = engine_->audio_tracks();
    if (tracks.size() < 2) {
        notice(tracks.empty() ? "this file has no sound" : "this file has one sound track: " + nitid::audio_track_label(tracks[0]));
        return;
    }
    const int cur = engine_->audio_track();
    size_t next = 0;
    for (size_t i = 0; i < tracks.size(); ++i)
        if (tracks[i].id == cur) next = (i + 1) % tracks.size();
    select_audio_track(tracks[next].id);
}

// --- Chapters (0.13) --------------------------------------------------------------------------------------------------

void Player::seek_chapter(int index)
{
    const auto ch = engine_->chapters();
    if (!has_source_ || index < 0 || index >= int(ch.size())) return;
    engine_->seek(ch[size_t(index)].start_s);
    const std::string label = nitid::chapter_label(ch, index);
    std::println("Chapter: {} at {}", label, clock_text(ch[size_t(index)].start_s));
    notice(std::format("{} ({}/{})", label, index + 1, ch.size()));
}

void Player::step_chapter(int dir)
{
    if (!has_source_ || source_.live) return;
    const auto ch = engine_->chapters();
    if (ch.empty()) {
        std::println("Chapters: none in this file");
        notice("this file has no chapters");
        return;
    }
    const double pos = engine_->position();
    const int cur = nitid::chapter_at(ch, pos);
    if (dir > 0) {
        if (cur + 1 >= int(ch.size())) {
            std::println("Chapters: this is the last one");
            notice(playlist_.size() > 1 ? "this is the last chapter (F8: next file)" : "this is the last chapter");
            return;
        }
        seek_chapter(cur + 1);
    } else if (cur >= 0 && pos - ch[size_t(cur)].start_s > 3) {
        seek_chapter(cur);  // back to the start of this one
    } else if (cur > 0) {
        seek_chapter(cur - 1);
    } else {
        engine_->seek(0);
        std::println("Chapters: back to the start");
        notice("the start");
    }
}

bool Player::is_subtitle_file(const std::string& path) { return subtitle_ext(path); }

void Player::open_subtitles(const std::string& video, bool first)
{
    namespace fs = std::filesystem;
    std::vector<std::string> given = first ? opts_.sub_files : std::vector<std::string>{};
    std::vector<std::string> files = given;
    std::error_code ec;
    for (const auto& f : find_subtitle_files(video)) {
        const bool dup = std::any_of(files.begin(), files.end(), [&](const std::string& g) { return fs::equivalent(g, f, ec); });
        if (!dup) files.push_back(f);
    }
    std::vector<std::string> loaded_given;
    for (const auto& f : files) {
        try {
            engine_->load_subtitle_file(f);
            if (std::find(given.begin(), given.end(), f) != given.end()) loaded_given.push_back(f);
        } catch (const nitid::Error& e) {
            std::println(stderr, "{}", e.what());
            notice(e.what());
        }
    }
    const auto tracks = engine_->subtitle_tracks();
    if (tracks.empty()) return;
    const std::string want = first ? opts_.sub_track : std::string();
    int id = -1;
    auto find = [&](auto pred) {
        for (const auto& t : tracks)
            if (pred(t)) return t.id;
        return -1;
    };
    if (want == "off" || want == "no") {
        id = -1;
    } else if (!want.empty() && want.find_first_not_of("0123456789") == std::string::npos) {
        const size_t n = std::stoul(want);
        if (n >= 1 && n <= tracks.size()) id = tracks[n - 1].id;
        else std::println(stderr, "--sub-track {}: there are {} subtitle tracks", want, tracks.size());
    } else if (!want.empty()) {
        id = find([&](const nitid::SubtitleTrack& t) { return nitid::language_matches(t.language, want) && !t.forced; });
        if (id < 0) id = find([&](const nitid::SubtitleTrack& t) { return nitid::language_matches(t.language, want); });
        if (id < 0) std::println(stderr, "--sub-track {}: no subtitles in that language", want);
    } else if (!loaded_given.empty()) {
        id = find([&](const nitid::SubtitleTrack& t) { return t.external && t.path == loaded_given.front(); });
    } else {
        // The preferred languages in order (the file's default track first), then forced subtitles, then the file's
        // default track, then a subtitle file found next to the video.
        for (const auto& lang : sub_langs_) {
            id = find([&](const nitid::SubtitleTrack& t) { return nitid::language_matches(t.language, lang) && !t.forced && t.is_default; });
            if (id < 0) id = find([&](const nitid::SubtitleTrack& t) { return nitid::language_matches(t.language, lang) && !t.forced; });
            if (id >= 0) break;
        }
        if (id < 0) id = find([](const nitid::SubtitleTrack& t) { return t.forced; });
        if (id < 0) id = find([](const nitid::SubtitleTrack& t) { return t.is_default; });
        if (id < 0) id = find([](const nitid::SubtitleTrack& t) { return t.external; });
    }
    std::println("Subtitles: {} track{}", tracks.size(), tracks.size() == 1 ? "" : "s");
    for (size_t i = 0; i < tracks.size(); ++i)
        std::println("  {}{} {}", tracks[i].id == id ? "*" : " ", i + 1, nitid::subtitle_track_label(tracks[i]));
    if (id >= 0) select_subtitle(id);
}

void Player::select_subtitle(int id)
{
    try {
        engine_->select_subtitle(id);
    } catch (const nitid::Error& e) {
        std::println(stderr, "{}", e.what());
        notice(e.what());
        return;
    }
    if (id < 0) {
        std::println("Subtitles off");
        notice("subtitles off");
        return;
    }
    for (const auto& t : engine_->subtitle_tracks())
        if (t.id == id) {
            std::println("Subtitles: {}", nitid::subtitle_track_label(t));
            notice("subtitles: " + nitid::subtitle_track_label(t));
        }
}

bool Player::load_subtitle(const std::string& path)
{
    if (!has_source_ || source_.live) {
        notice("subtitles need a video file");
        return false;
    }
    int id = -1;
    try {
        id = engine_->load_subtitle_file(path);
    } catch (const nitid::Error& e) {
        std::println(stderr, "{}", e.what());
        notice(e.what());
        return false;
    }
    select_subtitle(id);
    return true;
}

void Player::cycle_subtitles()
{
    const auto tracks = engine_->subtitle_tracks();
    if (tracks.empty()) {
        notice("no subtitles (open a subtitle file from the Subtitles panel, or drop one on the window)");
        return;
    }
    const int cur = engine_->subtitle();
    int next = tracks.front().id;
    if (cur >= 0) {
        next = -1;
        for (size_t i = 0; i < tracks.size(); ++i)
            if (tracks[i].id == cur) next = i + 1 < tracks.size() ? tracks[i + 1].id : -1;
    }
    select_subtitle(next);
}

void Player::set_subtitle_style(const nitid::SubtitleStyle& s)
{
    if (s == sub_style_) return;
    const bool encoding = s.encoding != sub_style_.encoding;
    sub_style_ = s;
    engine_->set_subtitle_style(s);
    sub_style_dirty_ = true;
    if (!encoding) return;
    // Read the subtitle file shown again in the new encoding.
    for (const auto& t : engine_->subtitle_tracks()) {
        if (t.id != engine_->subtitle() || !t.external || t.bitmap) continue;
        try {
            engine_->load_subtitle_file(t.path);
            notice(std::format("subtitles: {} read as {}", t.title, s.encoding));
        } catch (const nitid::Error& e) {
            std::println(stderr, "{}", e.what());
            notice(e.what());
        }
    }
}

void Player::set_subtitle_languages(std::vector<std::string> langs)
{
    if (langs == sub_langs_) return;
    sub_langs_ = std::move(langs);
    sub_style_dirty_ = true;
}

void Player::save_subtitle_style()
{
    sub_style_dirty_ = false;
    t_sub_saved_ = clock_type::now();
    std::string err;
    if (!nitid::save_subtitle_style(sub_style_, sub_langs_, &err)) std::println(stderr, "subtitles: {}", err);
}

void Player::open_live(const std::string& target)
{
    save_position();
    open_path_.clear();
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
    media_changed();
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
    run_mpris_commands();
    publish_mpris();
    const double t = now();
    if (was_camera_ && !engine_->camera_active()) {  // stopped by an error (e.g. the device went away)
        was_camera_ = false;
        notice("virtual camera stopped: " + engine_->stats().camera_note);
    }
    if (sub_style_dirty_ && seconds_since(t_sub_saved_) >= 1.0) save_subtitle_style();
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
            save_position();  // watched to the end: forgotten
            if (opts_.exit_at_end) return false;
            // The next file in the playlist (one that opens). Test runs with a time limit or captures go on only
            // through files given on the command line.
            const bool test_exit = opts_.quit_after_s > 0 || captures_requested_;
            if (opts_.auto_next && playlist_index_ >= 0 && (!test_exit || playlist_from_args_))
                for (int i = playlist_index_ + 1; i < int(playlist_.size()); ++i) {
                    std::println("Next in the playlist: {} / {}", i + 1, playlist_.size());
                    if (play_index(i)) return true;
                }
            if (exit_at_end_) return false;
        }
        ended_ = !playing;
        if (resume_on_ && !source_.live && !ended_ && seconds_since(t_resume_saved_) >= 5) save_position();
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
    if (!ended_) save_position();
    if (has_source_) std::println("{}", stats_report(source_, settings_, engine_->stats()));
    if (sub_style_dirty_) save_subtitle_style();
}

void Player::run_mpris_commands()
{
    if (!mpris_) return;
    for (const auto& c : mpris_->take_commands()) {
        using C = MprisCommand;
        static const char* names[] = {"Play", "Pause", "PlayPause", "Stop", "Next", "Previous", "Seek", "SetPosition",
                                      "Volume", "Rate", "OpenUri", "Quit"};
        std::println("Media controls: {}{}", names[c.kind],
                     c.kind == C::SeekBy || c.kind == C::SetPosition || c.kind == C::SetVolume || c.kind == C::SetRate
                         ? std::format(" {:.2f}", c.value)
                         : c.kind == C::OpenUri ? " " + c.text : "");
        const bool file = has_source_ && !source_.live;
        switch (c.kind) {
            case C::Play:
                if (has_source_ && (ended_ || engine_->paused())) dispatch(Action::TogglePause);
                break;
            case C::Pause:
                if (has_source_ && !ended_ && !engine_->paused()) dispatch(Action::TogglePause);
                break;
            case C::PlayPause: dispatch(Action::TogglePause); break;
            case C::Stop:
                if (has_source_) engine_->set_paused(true);
                if (file) engine_->seek(0);
                break;
            case C::Next: step_file(+1); break;
            case C::Previous: step_file(-1); break;
            case C::SeekBy:
                if (file) engine_->seek(std::max(0.0, engine_->position() + c.value));
                break;
            case C::SetPosition:  // only for the file open now, and inside it
                if (file && c.track == track_seq_ && c.value >= 0 && (source_.duration_s <= 0 || c.value <= source_.duration_s))
                    engine_->seek(c.value);
                break;
            case C::SetVolume:
                engine_->set_volume(float(std::clamp(c.value, 0.0, 2.0)));
                if (c.value > 0 && engine_->muted()) engine_->set_muted(false);
                break;
            case C::SetRate:  // MPRIS: a rate of 0 means pause
                if (c.value > 0) set_speed(c.value);
                else if (has_source_ && !ended_ && !engine_->paused()) dispatch(Action::TogglePause);
                break;
            case C::OpenUri: open_file(c.text); break;
            case C::Quit: dispatch(Action::Quit); break;
        }
    }
}

void Player::publish_mpris()
{
    if (!mpris_) return;
    MprisState s;
    s.has_source = has_source_;
    s.at = clock_type::now();
    if (has_source_) {
        s.live = source_.live;
        s.paused = engine_->paused();
        s.ended = ended_;
        s.position = engine_->position();
        s.duration = source_.duration_s;
        s.speed = engine_->speed();
        s.title = std::filesystem::path(source_.name).stem().string();
        if (!source_.live && !open_path_.empty()) s.url = uri_from_path(open_path_);
        // A seek: the position moved more than a second away from where playing would have taken it.
        if (!s.live && mpris_last_pos_ >= 0) {
            const double played = s.paused || s.ended ? 0 : std::chrono::duration<double>(s.at - mpris_last_at_).count() * s.speed;
            if (std::abs(s.position - (mpris_last_pos_ + played)) > 1.0) ++seek_seq_;
        }
        mpris_last_pos_ = s.position;
        mpris_last_at_ = s.at;
    }
    s.volume = engine_->volume();
    s.muted = engine_->muted();
    s.track = track_seq_;
    s.seeks = seek_seq_;
    s.can_next = playlist_index_ >= 0 && playlist_index_ + 1 < int(playlist_.size());
    s.can_previous = playlist_index_ > 0;
    mpris_->publish(s);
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
        case Action::ToggleSubtitlePanel:
        case Action::ToggleFullscreen: return false;  // the app's
        case Action::TogglePlaylistPanel: return false;  // the app's
        case Action::CaptureScreen: open_live(""); return true;
        case Action::PrevFile: step_file(-1); return true;
        case Action::NextFile: step_file(+1); return true;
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
        case Action::CycleSubtitles: cycle_subtitles(); break;
        case Action::CycleAudioTrack: cycle_audio_track(); break;
        case Action::PrevChapter: step_chapter(-1); break;
        case Action::NextChapter: step_chapter(+1); break;
        case Action::SpeedDown: step_speed(-1); break;
        case Action::SpeedUp: step_speed(+1); break;
        case Action::SpeedReset: set_speed(1); break;
        case Action::ToggleSubtitles: {
            auto s = sub_style_;
            s.visible = !s.visible;
            set_subtitle_style(s);
            notice(s.visible ? "subtitles shown" : "subtitles hidden");
            break;
        }
        case Action::SubtitlesEarlier:
        case Action::SubtitlesLater: {
            auto s = sub_style_;
            s.delay_s = std::round((s.delay_s + (a == Action::SubtitlesLater ? 0.1 : -0.1)) * 1000) / 1000;
            set_subtitle_style(s);
            notice(std::format("subtitle delay {:+.0f} ms", s.delay_s * 1000));
            break;
        }
        case Action::ResetStats: engine_->reset_stats(); break;
        case Action::PrintStats: std::println("{}", stats_line(settings_, engine_->stats())); break;
        default: break;
    }
    apply_settings();
    return true;
}

} // namespace nitid_app
