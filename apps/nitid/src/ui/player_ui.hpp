#pragma once

// The player's on-screen controls (Dear ImGui): a control bar at the bottom (play / pause, position, seek bar,
// volume, panel buttons), a settings panel (upscaling, frame generation, sound), a stats panel and a help panel.
// The bar hides itself while the video plays and the mouse is still. Drawn between Overlay::begin_frame() and
// end_frame().
#include "key_bindings.hpp"

#include <nitid/nitid.hpp>

#include <optional>
#include <string>
#include <vector>

namespace nitid_app {

// What the UI asks the app to do (things the app owns: files, window, settings).
struct UiActions {
    bool open_file = false;          // show the file dialog
    bool open_lut = false;           // choose a .cube LUT
    bool capture_screen = false;     // start screen capture
    bool toggle_fullscreen = false;
    bool toggle_record = false;      // start / stop recording
    bool toggle_camera = false;      // virtual camera on / off
    double set_speed = 0;            // > 0: play at this speed
    int select_subtitle = -2;        // >= -1: show this subtitle track (-1: off)
    bool open_subtitle = false;      // choose a subtitle file
    bool subtitle_style_changed = false;  // apply subtitle_style()
    bool subtitle_languages_changed = false;  // apply subtitle_languages()
    bool settings_changed = false;   // apply PlayerUi's copy of the settings
    int play_index = -1;             // >= 0: play this file of the playlist (0.13)
    int step_file = 0;               // -1 / +1: previous / next file
    int select_audio = -1;           // >= 0: play this sound track (AudioTrack::id)
    int seek_chapter = -1;           // >= 0: go to this chapter
    bool quit = false;
};

struct UiState {
    bool visible = true;         // Tab hides everything
    bool show_settings = false;
    bool show_subtitles = false;
    bool show_stats = false;
    bool show_help = false;
    bool show_playlist = false;  // 0.13: files and chapters
};

class PlayerUi {
public:
    // source: nullptr before a file is open. now_s: app clock (for auto-hide). error: last error to show, or empty.
    UiActions draw(nitid::Engine& engine, nitid::Settings& settings, const nitid::SourceInfo* source, bool ended,
                   bool fullscreen, double now_s, const std::string& error);
    void note_mouse_activity(double now_s) { last_activity_s_ = now_s; }
    bool controls_shown() const { return controls_shown_; }  // the app hides the mouse pointer when false
    UiState& state() { return state_; }
    void set_keys(const KeyMap* keys) { keys_ = keys; }  // for the help panel
    // A short message shown at the top of the window for a few seconds ("preset: Film", "recording ...").
    // Subtitles: the tracks, the one shown, the style and the preferred languages (the panel edits copies).
    void set_subtitles(std::vector<nitid::SubtitleTrack> tracks, int selected, const nitid::SubtitleStyle& style,
                       const std::vector<std::string>& languages);
    const nitid::SubtitleStyle& subtitle_style() const { return sub_style_; }
    std::vector<std::string> subtitle_languages() const;
    // The virtual camera's status when it isn't sending (Player::camera_note) and whether a password prompt is open.
    void set_camera_status(std::string note, bool pending) { camera_note_ = std::move(note), camera_pending_ = pending; }
    void notice(std::string text, double now_s) { notice_ = std::move(text), notice_until_s_ = now_s + 2.5; }
    // The playlist, the sound tracks and the chapters (0.13): set when Player::media_version() changes.
    void set_media(std::vector<std::string> playlist, int index, std::vector<nitid::AudioTrack> audio, int audio_selected,
                   std::vector<nitid::Chapter> chapters);

private:
    void control_bar(nitid::Engine& e, const nitid::SourceInfo& src, bool ended, bool fullscreen, UiActions& a);
    void settings_panel(nitid::Engine& e, nitid::Settings& s, const nitid::Stats& st, UiActions& a);
    void stats_panel(const nitid::SourceInfo& src, const nitid::Stats& st, const nitid::Settings& s);
    void help_panel();
    void subtitle_panel(UiActions& a);
    void compare_overlay(nitid::Engine& e, const nitid::Stats& st);
    void presets_section(nitid::Settings& s);
    void playlist_panel(nitid::Engine& e, const nitid::SourceInfo* src, UiActions& a);

    UiState state_;
    double last_activity_s_ = 0;
    bool controls_shown_ = true;
    double last_seek_s_ = -1;  // throttles seeking while the seek bar is dragged
    const KeyMap* keys_ = nullptr;
    std::string notice_;
    std::vector<nitid::SubtitleTrack> sub_tracks_;
    int sub_selected_ = -1;
    nitid::SubtitleStyle sub_style_;
    char sub_langs_[128] = {};
    bool sub_langs_editing_ = false;
    std::vector<std::string> fonts_;  // read when the panel opens
    std::string camera_note_;
    bool camera_pending_ = false;
    std::vector<std::string> playlist_, playlist_names_;
    int playlist_index_ = -1;
    bool playlist_scroll_ = false;  // scroll the panel's list to the file playing
    std::vector<nitid::AudioTrack> audio_tracks_;
    int audio_selected_ = -1;
    std::vector<nitid::Chapter> chapters_;
    double notice_until_s_ = 0;
    // Presets section
    std::vector<std::string> presets_;
    bool presets_loaded_ = false;
    int preset_sel_ = -1;
    char preset_name_[65] = {};
    std::string preset_msg_;
};

} // namespace nitid_app
