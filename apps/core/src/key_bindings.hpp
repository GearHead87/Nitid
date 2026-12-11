#pragma once

// Keyboard shortcuts -> player actions. Every action has a name and default keys; ~/.config/nitid/keys.conf can
// change them ("action = key", "action = key, key2", "action = none"). The help (F1, and the list printed at start)
// always shows the keys in use. (Keys without modifiers; gamepad later.)
#include <SDL3/SDL_keycode.h>

#include <optional>
#include <span>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nitid_app {

enum class Action {
    Quit,
    TogglePause,
    SeekBack,
    SeekForward,
    SeekBackLong,
    SeekForwardLong,
    SeekStart,
    VolumeUp,
    VolumeDown,
    ToggleMute,
    AudioEarlier,
    AudioLater,
    ToggleFullscreen,
    CycleUpscaler,
    CycleUpscalerQuality,
    ToggleFrameGen,
    CycleFrameGenQuality,
    ToggleEnhance,
    CycleEnhanceStyle,
    EnhanceWeaker,
    EnhanceStronger,
    SwitchFrameGenKind,
    MultiplierMatchDisplay,
    Multiplier2,
    Multiplier3,
    Multiplier4,
    Multiplier6,
    ToggleSceneCuts,
    ToggleCompare,
    ToggleLiveMode,
    ResetStats,
    PrintStats,
    ShowHelp,
    ToggleUi,
    ToggleStatsPanel,
    ToggleSettingsPanel,
    OpenFile,
    CaptureScreen,
    NextPreset,
    ToggleRecord,
    ToggleCamera,
    CycleSubtitles,
    ToggleSubtitles,
    SubtitlesEarlier,
    SubtitlesLater,
    ToggleSubtitlePanel,
    SpeedDown,
    SpeedUp,
    SpeedReset,
    CycleAudioTrack,
    PrevChapter,
    NextChapter,
    PrevFile,
    NextFile,
    TogglePlaylistPanel,
};

struct ActionInfo {
    Action action;
    std::string_view name;  // in keys.conf
    std::string_view help;
    SDL_Keycode key1, key2; // defaults (SDLK_UNKNOWN: none)
};
std::span<const ActionInfo> actions();

// The keys in use.
class KeyMap {
public:
    KeyMap();  // the defaults
    // Applies a keys.conf over the defaults. A missing file is fine. Returns one warning per line that can't be used
    // (unknown action or key, a key used twice: the later line wins).
    std::vector<std::string> load(const std::string& path);
    std::vector<std::string> load_text(std::string_view text);
    std::optional<Action> action_for(SDL_Keycode key) const;
    std::vector<SDL_Keycode> keys_for(Action a) const;
    std::string keys_text(Action a) const;  // "Space", "F11 / F", "" (none)
    std::string to_text() const;            // every action in keys.conf form
    static std::string default_path();      // $XDG_CONFIG_HOME/nitid/keys.conf

private:
    std::vector<std::pair<SDL_Keycode, Action>> map_;
};

} // namespace nitid_app
