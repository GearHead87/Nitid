#pragma once

// The bridge between the QML interface and the shared player logic (apps/core: Player).
//
// Threads: the engine is used only on Qt's render thread. QML calls (buttons, sliders, keys) run on the GUI thread
// and are queued as commands; render() applies them there before each frame, then renders and copies the state
// (settings, stats, playback) into a snapshot. The GUI thread turns the latest snapshot into the QML properties
// below about 30 times a second. Player hooks (notices, the title, app actions such as panels and fullscreen)
// come back to the GUI thread as queued calls.
//
// What the user edits (settings, layers, compare line, volume, sound offset) the GUI thread keeps its own copy of:
// a change shows at once (the same frame the engine gets it), and snapshots taken before the render thread has
// applied every queued command don't overwrite it (they would move a dragged slider or the compare line back).
#include "app_options.hpp"
#include "key_bindings.hpp"
#include "player.hpp"

#include <QObject>
#include <QStringList>
#include <QTimer>
#include <QUrl>
#include <QVariantList>
#include <QVariantMap>

#include <atomic>
#include <chrono>
#include <functional>
#include <memory>
#include <mutex>
#include <thread>
#include <vector>

#include <vulkan/vulkan.h>

class QQuickView;
class QVulkanDeviceFunctions;
class QVulkanInstance;

namespace nitid_qt {

class Bridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)           // playback, sizes, status texts (~30 Hz)
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY settingsChanged)  // nitid::Settings, one key per control
    Q_PROPERTY(QVariantList layers READ layers NOTIFY settingsChanged)     // the DLSS 5 layers in use
    Q_PROPERTY(QVariantMap controls READ controls NOTIFY controlsChanged)  // compareSplit, volume, muted, audioDelayMs, speed
    Q_PROPERTY(QVariantList speedSteps READ speed_steps CONSTANT)       // [{value, text}] for the speed menu
    Q_PROPERTY(QVariantMap subtitles READ subtitles NOTIFY subtitlesChanged)  // tracks, selected, style, languages
    // 0.13: playlist [{name, path}], index, audioTracks [{id, label}], audioTrack, audioLabel, chapters [{start, time, label}]
    Q_PROPERTY(QVariantMap media READ media NOTIFY mediaChanged)
    Q_PROPERTY(QVariantMap caps READ caps CONSTANT)                     // what this machine can do
    Q_PROPERTY(QVariantList keyList READ key_list CONSTANT)             // [{keys, help}] for the keys panel
    Q_PROPERTY(QString keysPath READ keys_path CONSTANT)
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QString presetDir READ preset_dir CONSTANT)
    Q_PROPERTY(bool uiVisible READ ui_visible NOTIFY uiChanged)
    Q_PROPERTY(bool showSettings READ show_settings WRITE set_show_settings NOTIFY uiChanged)
    Q_PROPERTY(bool showSubtitles READ show_subtitles WRITE set_show_subtitles NOTIFY uiChanged)
    Q_PROPERTY(bool showStats READ show_stats WRITE set_show_stats NOTIFY uiChanged)
    Q_PROPERTY(bool showHelp READ show_help WRITE set_show_help NOTIFY uiChanged)
    Q_PROPERTY(bool showPlaylist READ show_playlist WRITE set_show_playlist NOTIFY uiChanged)
    Q_PROPERTY(bool fullscreen READ fullscreen NOTIFY uiChanged)

public:
    explicit Bridge(nitid_app::AppOptions options, QObject* parent = nullptr);
    ~Bridge() override;

    // Start-up (GUI thread, before the window shows): keys, engine, texture output, settings.
    nitid::Engine& create_engine(const std::vector<std::string>& instance_extensions, uint32_t width, uint32_t height,
                                 double refresh_hz);
    void set_view(QQuickView* view);  // for the title, fullscreen, window size, grabs
    void start();                     // opens what the command line asked for (Player::start)
    void finish();                    // the final report (after the event loop)
    // Why playback had to stop (the GPU failed while playing); empty normally. Read after the render threads ended.
    const std::string& fatal_error() const { return fatal_error_; }
    nitid_app::Player& player() { return *player_; }

    // Render thread, once per frame (QQuickWindow::beforeRendering): queued commands, then the frame into `cmd`.
    void render(void* vk_command_buffer);

    // While Qt doesn't draw the window (minimized, on another virtual desktop, the screen locked: Qt stops rendering
    // a window that isn't shown), a thread of ours renders the frames instead, at the display's rate, so the video,
    // its sound and the desktop's media controls carry on. When Qt draws again it takes over at its next frame.
    // (Without this the picture stopped while the sound went on, and the sound fell silent once the window came back.)
    void start_hidden_renderer(QVulkanInstance* instance, const nitid::VulkanDevice& device, double refresh_hz);
    void stop_hidden_renderer();  // GUI thread, before finish()

    // --- QML ---------------------------------------------------------------------------------------------------
    Q_INVOKABLE void act(const QString& action);     // an action by its keys.conf name ("pause", "record", ...)
    Q_INVOKABLE bool key(int qt_key, bool auto_repeat);  // a key press; false if no action uses it
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void setVolume(double gain);         // 0..2
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setAudioDelayMs(double ms);
    Q_INVOKABLE void setCompareSplit(double split);  // 0..1
    Q_INVOKABLE void setSpeed(double speed);         // 0.25..4
    Q_INVOKABLE void openFile(const QUrl& file);
    Q_INVOKABLE void openFiles(const QList<QUrl>& files);  // dropped together: several videos become the playlist
    // Playlist, sound tracks, chapters (0.13)
    Q_INVOKABLE void playIndex(int index);
    Q_INVOKABLE void stepFile(int direction);  // -1 previous, +1 next
    Q_INVOKABLE void selectAudioTrack(int id);
    Q_INVOKABLE void seekChapter(int index);
    Q_INVOKABLE void setLut(const QUrl& file);       // empty: no LUT
    Q_INVOKABLE void setSetting(const QString& key, const QVariant& value);
    Q_INVOKABLE void setLayer(int index, const QString& key, const QVariant& value);
    Q_INVOKABLE void addLayer();
    Q_INVOKABLE void copyLayer(int index);
    Q_INVOKABLE void removeLayer(int index);
    Q_INVOKABLE void resetLayer(int index);
    Q_INVOKABLE void resetPicture();
    Q_INVOKABLE void defaults();
    Q_INVOKABLE void refreshPresets();
    Q_INVOKABLE void loadPreset(const QString& name);
    Q_INVOKABLE void savePreset(const QString& name);
    Q_INVOKABLE void deletePreset(const QString& name);
    Q_INVOKABLE bool validPresetName(const QString& name) const;
    Q_INVOKABLE QString clockText(double seconds) const;
    // Subtitles (0.11)
    Q_INVOKABLE void selectSubtitle(int id);  // -1: off
    Q_INVOKABLE void loadSubtitle(const QUrl& file);
    Q_INVOKABLE void openSubtitleDialog() { emit openSubtitleRequested(); }
    Q_INVOKABLE void setSubtitleStyle(const QString& key, const QVariant& value);
    Q_INVOKABLE void resetSubtitleLook();
    Q_INVOKABLE void setSubtitleLanguages(const QString& languages);  // "en, bn"
    Q_INVOKABLE QStringList subtitleFonts();  // installed font families (read once)

    QVariantMap state() const { return state_; }
    QVariantMap settings() const { return settings_; }
    QVariantList layers() const { return layers_; }
    QVariantMap controls() const { return controls_; }
    QVariantList speed_steps() const;
    QVariantMap subtitles() const { return subtitles_; }
    QVariantMap media() const { return media_props_; }
    QVariantMap caps() const { return caps_; }
    QVariantList key_list() const;
    QString keys_path() const;
    QStringList presets() const { return presets_; }
    QString preset_dir() const;
    bool ui_visible() const { return ui_visible_; }
    bool show_settings() const { return show_settings_; }
    bool show_stats() const { return show_stats_; }
    bool show_subtitles() const { return show_subtitles_; }
    void set_show_subtitles(bool v);
    bool show_help() const { return show_help_; }
    bool show_playlist() const { return show_playlist_; }
    void set_show_playlist(bool v);
    bool fullscreen() const { return fullscreen_; }
    void set_show_settings(bool v);
    void set_show_stats(bool v);
    void set_show_help(bool v);

signals:
    void stateChanged();
    void settingsChanged();  // only when a setting or layer changed
    void controlsChanged();
    void subtitlesChanged();
    void mediaChanged();
    void openSubtitleRequested();
    void presetsChanged();
    void uiChanged();
    void notice(const QString& text);
    void presetMessage(const QString& text);
    void openFileRequested();
    void openLutRequested();

private:
    // What the user edits: the GUI thread's copy, and the snapshot's.
    struct Edited {
        nitid::Settings settings;
        float volume = 1;
        bool muted = false;
        double audio_delay = 0;
        float split = 0.5f;
        double speed = 1;
        nitid::SubtitleStyle subs;
    };
    struct Command {
        uint64_t seq = 0;
        bool edits_settings = false;  // applied to the engine once after a run of them (Player::apply_settings)
        std::function<void(nitid_app::Player&)> run;
    };
    void post(std::function<void(nitid_app::Player&)> run, bool edits_settings = false);  // GUI thread -> render thread
    void on_gui(std::function<void()> f);          // any thread -> GUI thread
    void app_action(nitid_app::Action a);          // GUI thread
    void edit_settings(std::function<void(nitid::Settings&)> f);  // a settings change, applied on the render thread
    void take_snapshot();                          // render thread
    void render_locked(VkCommandBuffer cmd);       // render() / the hidden renderer, with render_mutex_ held
    void render_frame(VkCommandBuffer cmd);        // render_locked's work, which may throw
    void hidden_renderer_loop(double period_s);
    void update_properties();                      // GUI thread, from the latest snapshot
    void edited(bool settings, bool controls, bool subs = false);  // GUI thread: the copy changed; QML hears it once per event pass
    void edit_subtitles(std::function<void(nitid::SubtitleStyle&)> f);  // a subtitle style change
    void flush_edits();                            // GUI thread: settings / controls properties from the copy
    void fit_window(const nitid::SourceInfo& src); // GUI thread, first file only

    struct Snapshot;
    // The playlist, sound tracks and chapters: copied by the render thread when Player::media_version() changes.
    struct Media {
        uint64_t version = 0;
        std::vector<std::string> playlist;
        int index = -1;
        std::vector<nitid::AudioTrack> audio;
        int audio_selected = -1;
        std::vector<nitid::Chapter> chapters;
    };
    nitid_app::AppOptions opts_;
    std::unique_ptr<nitid_app::Player> player_;
    nitid_app::KeyMap keys_;  // GUI thread's copy (the player's, after keys.conf)
    QQuickView* view_ = nullptr;

    std::mutex mutex_;  // guards commands_ and snapshot_
    std::vector<Command> commands_;
    std::unique_ptr<Snapshot> snapshot_;
    uint64_t snapshot_version_ = 0, shown_version_ = 0;
    Media media_;                                         // guarded by mutex_
    uint64_t media_written_ = ~uint64_t(0);               // render thread: the version in media_
    uint64_t media_shown_ = ~uint64_t(0);                 // GUI thread: the version in media_props_
    std::vector<nitid::Chapter> chapters_;                // GUI thread: for the chapter shown in state
    uint64_t posted_seq_ = 0;   // the last command queued (GUI thread writes, under mutex_)
    uint64_t applied_seq_ = 0;  // the last command run (render thread)
    Edited gui_;                // the GUI thread's copy of what the user edits
    bool settings_dirty_ = false, controls_dirty_ = false, subs_dirty_ = false, flush_pending_ = false;
    std::vector<nitid::SubtitleTrack> sub_tracks_;  // from the latest snapshot
    int sub_selected_ = -1;
    std::vector<std::string> sub_langs_;
    QStringList fonts_;
    QTimer timer_;
    std::atomic<bool> quitting_{false};
    std::string fatal_error_;
    // The hidden renderer: render_mutex_ makes it and Qt's render thread take turns with the engine (and the queue).
    std::mutex render_mutex_;
    std::atomic<std::chrono::steady_clock::rep> last_qt_render_{0};  // steady_clock ticks of Qt's last frame
    std::thread hidden_thread_;
    std::atomic<bool> hidden_stop_{false};
    QVulkanDeviceFunctions* vk_ = nullptr;
    nitid::VulkanDevice vk_device_{};
    VkCommandPool hidden_pool_ = VK_NULL_HANDLE;
    VkCommandBuffer hidden_cmd_ = VK_NULL_HANDLE;
    VkFence hidden_fence_ = VK_NULL_HANDLE;
    std::atomic<bool> ui_visible_atomic_{true};  // read by the capture hook on the render thread

    QVariantMap state_, settings_, controls_, subtitles_, caps_, media_props_;
    QVariantList layers_;
    QStringList presets_;
    bool show_subtitles_ = false, show_playlist_ = false;
    bool ui_visible_ = true, show_settings_ = false, show_stats_ = false, show_help_ = false, fullscreen_ = false;
    bool shaped_ = false;
};

} // namespace nitid_qt
