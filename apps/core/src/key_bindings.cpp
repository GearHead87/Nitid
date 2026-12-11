#include "key_bindings.hpp"

#include <SDL3/SDL_keyboard.h>

#include <algorithm>
#include <array>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>

namespace nitid_app {

namespace {

constexpr SDL_Keycode kNone = SDLK_UNKNOWN;
constexpr std::array kActions = {
    ActionInfo{Action::Quit, "quit", "quit", SDLK_ESCAPE, SDLK_Q},
    ActionInfo{Action::TogglePause, "pause", "pause / play", SDLK_SPACE, SDLK_MEDIA_PLAY_PAUSE},
    ActionInfo{Action::SeekBack, "seek-back", "seek back 5 s", SDLK_LEFT, kNone},
    ActionInfo{Action::SeekForward, "seek-forward", "seek forward 5 s", SDLK_RIGHT, kNone},
    ActionInfo{Action::SeekBackLong, "seek-back-long", "seek back 60 s", SDLK_PAGEDOWN, kNone},
    ActionInfo{Action::SeekForwardLong, "seek-forward-long", "seek forward 60 s", SDLK_PAGEUP, kNone},
    ActionInfo{Action::SeekStart, "seek-start", "back to the start", SDLK_HOME, kNone},
    ActionInfo{Action::PrevChapter, "chapter-back", "previous chapter (or back to the start of this one)", SDLK_SEMICOLON, kNone},
    ActionInfo{Action::NextChapter, "chapter-next", "next chapter", SDLK_APOSTROPHE, kNone},
    ActionInfo{Action::PrevFile, "previous-file", "previous file in the playlist", SDLK_F7, SDLK_MEDIA_PREVIOUS_TRACK},
    ActionInfo{Action::NextFile, "next-file", "next file in the playlist", SDLK_F8, SDLK_MEDIA_NEXT_TRACK},
    ActionInfo{Action::TogglePlaylistPanel, "playlist", "playlist panel (the files, chapters)", SDLK_F6, kNone},
    ActionInfo{Action::VolumeUp, "volume-up", "volume up", SDLK_UP, kNone},
    ActionInfo{Action::VolumeDown, "volume-down", "volume down", SDLK_DOWN, kNone},
    ActionInfo{Action::ToggleMute, "mute", "mute", SDLK_M, kNone},
    ActionInfo{Action::CycleAudioTrack, "audio-track", "next sound track (language, commentary)", SDLK_A, kNone},
    ActionInfo{Action::AudioEarlier, "audio-earlier", "sound 10 ms earlier (A/V offset)", SDLK_COMMA, kNone},
    ActionInfo{Action::AudioLater, "audio-later", "sound 10 ms later", SDLK_PERIOD, kNone},
    ActionInfo{Action::ToggleFullscreen, "fullscreen", "fullscreen", SDLK_F11, SDLK_F},
    ActionInfo{Action::CycleUpscaler, "upscaler", "upscaler: VSR (AI) / DLSS (AI) / FSR 1 / NIS / off", SDLK_V, kNone},
    ActionInfo{Action::CycleUpscalerQuality, "upscaler-quality", "VSR quality: low / medium / high / ultra", SDLK_B, kNone},
    ActionInfo{Action::ToggleFrameGen, "frame-gen", "frame generation on / off", SDLK_G, kNone},
    ActionInfo{Action::CycleFrameGenQuality, "frame-gen-quality", "frame gen quality: low / medium / high (DLSS: full / lite)", SDLK_H, kNone},
    ActionInfo{Action::SwitchFrameGenKind, "frame-gen-kind", "frame generation: VFX / DLSS", SDLK_D, kNone},
    ActionInfo{Action::ToggleEnhance, "enhance", "DLSS 5 (neural rendering) on / off", SDLK_E, kNone},
    ActionInfo{Action::CycleEnhanceStyle, "enhance-style", "DLSS 5 style: default / natural / cinematic (first layer)", SDLK_N, kNone},
    ActionInfo{Action::EnhanceWeaker, "enhance-weaker", "DLSS 5 intensity -10% (first layer)", SDLK_LEFTBRACKET, kNone},
    ActionInfo{Action::EnhanceStronger, "enhance-stronger", "DLSS 5 intensity +10% (first layer)", SDLK_RIGHTBRACKET, kNone},
    ActionInfo{Action::MultiplierMatchDisplay, "multiplier-display", "frame gen: one frame per display refresh", SDLK_0, kNone},
    ActionInfo{Action::Multiplier2, "multiplier-2", "frame gen: 2x", SDLK_2, kNone},
    ActionInfo{Action::Multiplier3, "multiplier-3", "frame gen: 3x", SDLK_3, kNone},
    ActionInfo{Action::Multiplier4, "multiplier-4", "frame gen: 4x", SDLK_4, kNone},
    ActionInfo{Action::Multiplier6, "multiplier-6", "frame gen: 6x (DLSS, RTX 50)", SDLK_6, kNone},
    ActionInfo{Action::ToggleSceneCuts, "scene-cuts", "scene-cut detection on / off", SDLK_C, kNone},
    ActionInfo{Action::ToggleCompare, "compare", "compare: original | Nitid side by side (drag to move the line)", SDLK_X, kNone},
    ActionInfo{Action::ToggleLiveMode, "live-mode", "screen capture: low latency / smooth (frame generation)", SDLK_L, kNone},
    ActionInfo{Action::NextPreset, "next-preset", "load the next saved preset", SDLK_K, kNone},
    ActionInfo{Action::ToggleRecord, "record", "record the picture (and the file's sound) / stop", SDLK_F9, kNone},
    ActionInfo{Action::ToggleCamera, "camera", "virtual camera on / off (the picture as a webcam, v4l2loopback)", SDLK_F10, kNone},
    ActionInfo{Action::CycleSubtitles, "subtitles", "next subtitle track (and off)", SDLK_J, kNone},
    ActionInfo{Action::ToggleSubtitles, "subtitles-visible", "show / hide subtitles", SDLK_Y, kNone},
    ActionInfo{Action::SubtitlesEarlier, "subtitles-earlier", "subtitles 100 ms earlier", SDLK_MINUS, kNone},
    ActionInfo{Action::SubtitlesLater, "subtitles-later", "subtitles 100 ms later", SDLK_EQUALS, kNone},
    ActionInfo{Action::ToggleSubtitlePanel, "subtitle-panel", "subtitles panel", SDLK_T, kNone},
    ActionInfo{Action::SpeedDown, "speed-down", "slower (0.25x .. 4x, the sound keeps its pitch)", SDLK_8, kNone},
    ActionInfo{Action::SpeedUp, "speed-up", "faster", SDLK_9, kNone},
    ActionInfo{Action::SpeedReset, "speed-normal", "normal speed", SDLK_BACKSPACE, kNone},
    ActionInfo{Action::ResetStats, "reset-stats", "reset stats", SDLK_R, kNone},
    ActionInfo{Action::PrintStats, "print-stats", "print stats to the terminal", SDLK_S, kNone},
    ActionInfo{Action::OpenFile, "open-file", "open a file", SDLK_O, kNone},
    ActionInfo{Action::CaptureScreen, "capture-screen", "capture a screen or window (the desktop asks which, every time)", SDLK_W, kNone},
    ActionInfo{Action::ToggleSettingsPanel, "settings", "settings panel", SDLK_P, kNone},
    ActionInfo{Action::ToggleStatsPanel, "stats", "stats panel", SDLK_I, kNone},
    ActionInfo{Action::ToggleUi, "toggle-ui", "hide / show all on-screen controls", SDLK_TAB, kNone},
    ActionInfo{Action::ShowHelp, "help", "this list of keys", SDLK_F1, kNone},
};

std::string_view trim(std::string_view s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

std::string key_name(SDL_Keycode k)
{
    const char* n = SDL_GetKeyName(k);
    return n && *n ? n : "?";
}

} // namespace

std::span<const ActionInfo> actions() { return kActions; }

KeyMap::KeyMap()
{
    for (const auto& a : kActions)
        for (SDL_Keycode k : {a.key1, a.key2})
            if (k != kNone) map_.emplace_back(k, a.action);
}

std::string KeyMap::default_path()
{
    namespace fs = std::filesystem;
    fs::path base;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = fs::path(h) / ".config";
    else return {};
    return (base / "nitid" / "keys.conf").string();
}

std::vector<std::string> KeyMap::load(const std::string& path)
{
    std::ifstream f(path);
    if (!f) return {};
    std::ostringstream ss;
    ss << f.rdbuf();
    auto warnings = load_text(ss.str());
    for (auto& w : warnings) w = path + ": " + w;
    return warnings;
}

std::vector<std::string> KeyMap::load_text(std::string_view text)
{
    std::vector<std::string> warnings;
    int line_no = 0;
    while (!text.empty()) {
        const size_t nl = text.find('\n');
        std::string_view line = trim(text.substr(0, nl));
        text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
        ++line_no;
        if (line.empty() || line.front() == '#') continue;
        const std::string where = "line " + std::to_string(line_no) + ": ";
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) {
            warnings.push_back(where + "expected action = key");
            continue;
        }
        const std::string_view name = trim(line.substr(0, eq));
        std::string_view keys = line.substr(eq + 1);
        if (const size_t c = keys.find(" # "); c != std::string_view::npos) keys = keys.substr(0, c);  // a comment after it
        keys = trim(keys);
        const auto it = std::find_if(kActions.begin(), kActions.end(), [&](const ActionInfo& a) { return a.name == name; });
        if (it == kActions.end()) {
            warnings.push_back(where + "unknown action \"" + std::string(name) + "\"");
            continue;
        }
        // Parse the keys first: a line with a bad key changes nothing.
        std::vector<SDL_Keycode> parsed;
        bool ok = true;
        if (keys != "none") {
            while (!keys.empty()) {
                // A ',' key is written as "Comma" (SDL's name for it is ","): split on ", " only.
                size_t sep = keys.find(", ");
                const std::string k(trim(keys.substr(0, sep)));
                keys = sep == std::string_view::npos ? std::string_view() : keys.substr(sep + 2);
                SDL_Keycode code = k == "Comma" ? SDLK_COMMA : SDL_GetKeyFromName(k.c_str());
                if (code == SDLK_UNKNOWN) {
                    warnings.push_back(where + "unknown key \"" + k + "\"");
                    ok = false;
                    break;
                }
                parsed.push_back(code);
            }
        }
        if (!ok) continue;
        std::erase_if(map_, [&](const auto& m) { return m.second == it->action; });
        for (SDL_Keycode code : parsed) {
            if (auto other = action_for(code); other) {
                const auto o = std::find_if(kActions.begin(), kActions.end(), [&](const ActionInfo& a) { return a.action == *other; });
                warnings.push_back(where + key_name(code) + " was " + std::string(o->name) + ", now " + std::string(name));
                std::erase_if(map_, [&](const auto& m) { return m.first == code; });
            }
            map_.emplace_back(code, it->action);
        }
    }
    return warnings;
}

std::optional<Action> KeyMap::action_for(SDL_Keycode key) const
{
    for (const auto& [k, a] : map_)
        if (k == key) return a;
    return std::nullopt;
}

std::vector<SDL_Keycode> KeyMap::keys_for(Action a) const
{
    std::vector<SDL_Keycode> keys;
    for (const auto& [k, act] : map_)
        if (act == a) keys.push_back(k);
    return keys;
}

std::string KeyMap::keys_text(Action a) const
{
    std::string t;
    for (SDL_Keycode k : keys_for(a)) t += (t.empty() ? "" : " / ") + key_name(k);
    return t;
}

std::string KeyMap::to_text() const
{
    std::string t = "# Nitid keys (" + default_path() + "): action = key[, key2], or none. Key names as SDL writes them\n"
                    "# (A, Space, Left, F11, PageUp, [, Comma, ...). Actions not listed keep their default keys.\n";
    for (const auto& a : kActions) {
        std::string keys;
        for (SDL_Keycode k : keys_for(a.action)) keys += (keys.empty() ? "" : ", ") + (k == SDLK_COMMA ? std::string("Comma") : key_name(k));
        t += std::string(a.name) + " = " + (keys.empty() ? "none" : keys) + "   # " + std::string(a.help) + "\n";
    }
    return t;
}

} // namespace nitid_app
