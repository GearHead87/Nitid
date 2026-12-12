#pragma once

// The player logic shared by the GUI apps (nitid with Dear ImGui, nitid-qt with Qt Quick): it owns the engine and
// does everything that is not drawing or window handling: opening files and live input, the actions behind the
// keys, presets, recording and the virtual camera, notices, the window title text, the terminal output, and the
// test hooks (--capture-at, --test-seek, --test-key, --test-pause, --quit-after).
//
// An app creates the window, calls create_engine() / attach_window on the engine / configure_engine() / start(),
// then once per display refresh: before_render(), engine().render_frame(), after_render(). Actions that belong to
// the app (quit, the file dialog, fullscreen, its panels) come back through Hooks::app_action.
#include "app_options.hpp"
#include "camera_setup.hpp"
#include "key_bindings.hpp"
#include "mpris.hpp"
#include "resume.hpp"

#include <nitid/nitid.hpp>

#include <chrono>
#include <functional>
#include <memory>
#include <string>
#include <vector>

namespace nitid_app {

class Player {
public:
    struct Hooks {
        // Actions the app owns: Quit, OpenFile, ToggleFullscreen, ToggleUi, ToggleStatsPanel, ToggleSettingsPanel,
        // ShowHelp.
        std::function<void(Action)> app_action;
        // A short message for the screen ("preset: Film", "recording ...").
        std::function<void(const std::string&)> notice;
        // title() changed (a file opened, settings changed, twice a second while playing).
        std::function<void()> title_changed;
        // A file opened (the app may fit its window to the video).
        std::function<void(const nitid::SourceInfo&)> file_opened;
        // The playlist, the sound tracks or the chapters changed (a file opened, files dropped): media_version() too.
        std::function<void()> media_changed;
        // Test hook --capture-at: the app saves the window image to this path itself (returns true), e.g. when its
        // toolkit draws the controls; otherwise (unset or false) the engine saves the window picture.
        std::function<bool(const std::string&)> capture_window;
    };

    Player(AppOptions options, Hooks hooks);
    ~Player();
    Player(const Player&) = delete;
    Player& operator=(const Player&) = delete;

    // Keys: the defaults, changed by keys.conf (SDL must be initialised: key names need it). Prints the warnings.
    void load_keys();
    // Creates the engine (prints the GPU and what it can do). instance_extensions: what the app's window needs.
    nitid::Engine& create_engine(const std::vector<std::string>& instance_extensions);
    // After the engine has its output (attach_window): settings, volume, sound delay, compare line.
    void configure_engine();
    // Opens what the command line asked for (file / screen capture / PipeWire), starts recording and the camera
    // if asked, and prints the keys. Starts the run clock (now()).
    void start();

    // Once per display refresh, before rendering: notices for a recording / camera the engine ended, test hooks.
    void before_render();
    // After rendering (playing: what render_frame() returned). Returns false when the app should quit (end of
    // video with --exit-at-end, --quit-after, the last --capture-at image saved).
    bool after_render(bool playing);
    // Prints the final report (when the app quits).
    void finish();

    // Desktop media controls (MPRIS, 0.14), started by start() unless --no-mpris. identity: the name the desktop
    // shows; desktop_entry: the app's .desktop file name (without .desktop), for its icon. Call before start().
    void enable_mpris(std::string identity, std::string desktop_entry);
    std::string mpris_name() const { return mpris_ ? mpris_->bus_name() : std::string(); }  // "" if not running

    // Does an action: the player's own, or Hooks::app_action for the app's.
    void dispatch(Action a);
    // Opens a file the user chose (dialog, drop): a file already in the playlist plays from there; any other one
    // makes its folder the playlist (or just the file, with --no-folder).
    bool open_file(const std::string& path);
    // Several files at once (dropped together): they become the playlist (folders add their videos), the first plays.
    bool open_files(const std::vector<std::string>& paths);
    void open_live(const std::string& pipewire_target);  // empty: screen capture through the portal
    void toggle_record(const std::string& path = {});    // empty: a new file in the recordings folder
    // Virtual camera on / off. Without --camera DEVICE it uses Nitid's v4l2loopback device, and if that needs the
    // driver loaded (or a device added), asks for permission first (CameraSetup: the desktop's password prompt).
    void toggle_camera();
    bool camera_pending() const { return camera_setup_.running(); }  // waiting for the password prompt
    // The camera's status line when it isn't sending: waiting for permission, the last problem, or the engine's note.
    std::string camera_note() const;
    void next_preset();

    // Subtitles (0.11). The style and preferred languages come from subtitles.conf (and the command line) and are
    // saved back when changed.
    std::vector<nitid::SubtitleTrack> subtitle_tracks() const { return engine_->subtitle_tracks(); }
    int subtitle() const { return engine_->subtitle(); }
    void select_subtitle(int id);                 // -1: off
    bool load_subtitle(const std::string& path);  // an external file; shows it. false: error() says why (notice too)
    void cycle_subtitles();

    // Sound tracks (0.13). A track chosen by hand is remembered by language for the next files in the playlist.
    std::vector<nitid::AudioTrack> audio_tracks() const { return engine_->audio_tracks(); }
    int audio_track() const { return engine_->audio_track(); }
    void select_audio_track(int id);
    void cycle_audio_track();

    // Chapters (0.13).
    std::vector<nitid::Chapter> chapters() const { return engine_->chapters(); }
    void seek_chapter(int index);
    void step_chapter(int direction);  // -1: back to this chapter's start (or the one before, near it), +1: the next

    // Playlist (0.13).
    const std::vector<std::string>& playlist() const { return playlist_; }
    int playlist_index() const { return playlist_index_; }  // -1: nothing from it open (live input)
    bool play_index(int index);
    void step_file(int direction);  // -1 previous, +1 next
    // Changes when the playlist, the sound tracks or the chapters change (a cheap check for the apps' copies).
    uint64_t media_version() const { return media_version_; }

    // Playback speed (0.12): the steps the keys and the speed menu use, and changing it (with a notice).
    static const std::vector<double>& speed_steps();
    void set_speed(double speed);
    void step_speed(int direction);  // -1 slower, +1 faster
    const nitid::SubtitleStyle& subtitle_style() const { return sub_style_; }
    void set_subtitle_style(const nitid::SubtitleStyle& s);
    const std::vector<std::string>& subtitle_languages() const { return sub_langs_; }
    void set_subtitle_languages(std::vector<std::string> langs);
    static bool is_subtitle_file(const std::string& path);  // by extension (drag and drop)
    void set_lut(const std::string& path);
    void apply_settings();  // after changing settings()

    nitid::Engine& engine() { return *engine_; }
    nitid::Settings& settings() { return settings_; }
    const AppOptions& options() const { return opts_; }
    const KeyMap& keys() const { return keys_; }
    const nitid::SourceInfo* source() const { return has_source_ ? &source_ : nullptr; }
    bool has_source() const { return has_source_; }
    bool ended() const { return ended_; }
    const std::string& error() const { return error_; }  // last error, shown until the next file opens
    std::string title() const;                             // window title: "Nitid" or the video and what runs
    double now() const;                                    // seconds since start()

private:
    void notice(const std::string& text);
    void title_changed();
    void start_camera(const std::string& device);
    void open_subtitles(const std::string& video, bool first_file);  // after a file opened: external files, then the track
    void save_subtitle_style();
    bool handle(Action a);  // false: not the player's
    bool open_path(const std::string& path);  // opens a file (playlist_index_ set by the caller)
    void choose_audio_track(bool first);      // after a file opened: --audio-track, else the language chosen last
    void resume_position(bool first);         // after a file opened: continue where it was left
    void save_position();                     // the open file's position, for resuming (or forgets it)
    void media_changed();
    void print_playlist(int index) const;  // when a new playlist is made
    void run_mpris_commands();             // before_render: what the desktop asked for
    void publish_mpris();                  // before_render: the state the desktop reads

    using clock_type = std::chrono::steady_clock;
    AppOptions opts_;
    Hooks hooks_;
    std::unique_ptr<nitid::Engine> engine_;
    KeyMap keys_;
    nitid::Settings settings_;
    nitid::FrameGen last_frame_gen_ = nitid::FrameGen::VfxFrameGen;  // G turns this back on
    std::string last_preset_;  // next-preset (K) goes on from here
    nitid::SourceInfo source_;
    bool has_source_ = false;
    bool ended_ = false;
    std::string error_;
    bool was_camera_ = false;
    CameraSetup camera_setup_;
    nitid::SubtitleStyle sub_style_;
    std::vector<std::string> sub_langs_;
    bool sub_style_dirty_ = false;
    bool first_open_ = true;  // --sub / --sub-track apply to the file from the command line
    // Playlist, sound track language, resume (0.13)
    std::vector<std::string> playlist_;
    int playlist_index_ = -1;
    bool playlist_from_args_ = false;  // several files / a folder on the command line: they play one after another
    std::string audio_lang_;           // the language of the sound track chosen last by hand
    ResumeStore resume_;
    bool resume_on_ = true;            // --resume / --no-resume, else off in test runs
    std::string open_path_;            // the file open ("" for live input)
    double saved_position_ = -1;       // the position last saved for resuming
    clock_type::time_point t_resume_saved_{};
    uint64_t media_version_ = 0;
    // Desktop media controls (0.14)
    std::unique_ptr<Mpris> mpris_;
    std::string mpris_identity_, mpris_desktop_;
    uint64_t track_seq_ = 0;  // a new number each time a file opens
    uint64_t seek_seq_ = 0;   // a new number each time the position jumps
    double mpris_last_pos_ = -1;
    clock_type::time_point mpris_last_at_{};
    clock_type::time_point t_sub_saved_{};
    std::string camera_note_;  // the last setup / start problem (cleared when the camera starts)
    bool was_recording_ = false;  // to notice when the engine ends a recording (seek, size change)
    // Run state
    clock_type::time_point t_start_ = clock_type::now(), t_title_ = t_start_, t_stats_ = t_start_;
    bool first_frame_ = true;
    bool captures_requested_ = false;
    bool exit_at_end_ = false;
    int frames_after_capture_ = 0;
};

// ~/Videos (XDG_VIDEOS_DIR from user-dirs.dirs) + /Nitid: where F9 recordings go.
std::string default_record_dir();

} // namespace nitid_app
