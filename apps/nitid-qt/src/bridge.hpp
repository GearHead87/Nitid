#pragma once

// The bridge between the QML interface and the shared player logic (apps/core: Player).
//
// Threads: the engine is used only on Qt's render thread. QML calls (buttons, sliders, keys) run on the GUI thread
// and are queued as commands; render() applies them there before each frame, then renders and copies the state
// (settings, stats, playback) into a snapshot. The GUI thread turns the latest snapshot into the QML properties
// below about 30 times a second. Player hooks (notices, the title, app actions such as panels and fullscreen)
// come back to the GUI thread as queued calls.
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
#include <functional>
#include <memory>
#include <mutex>
#include <vector>

class QQuickView;

namespace nitid_qt {

class Bridge : public QObject {
    Q_OBJECT
    Q_PROPERTY(QVariantMap state READ state NOTIFY stateChanged)        // playback, sizes, status texts
    Q_PROPERTY(QVariantMap settings READ settings NOTIFY stateChanged)  // nitid::Settings, one key per control
    Q_PROPERTY(QVariantList layers READ layers NOTIFY stateChanged)     // the DLSS 5 layers in use
    Q_PROPERTY(QVariantMap caps READ caps CONSTANT)                     // what this machine can do
    Q_PROPERTY(QVariantList keyList READ key_list CONSTANT)             // [{keys, help}] for the keys panel
    Q_PROPERTY(QString keysPath READ keys_path CONSTANT)
    Q_PROPERTY(QStringList presets READ presets NOTIFY presetsChanged)
    Q_PROPERTY(QString presetDir READ preset_dir CONSTANT)
    Q_PROPERTY(bool uiVisible READ ui_visible NOTIFY uiChanged)
    Q_PROPERTY(bool showSettings READ show_settings WRITE set_show_settings NOTIFY uiChanged)
    Q_PROPERTY(bool showStats READ show_stats WRITE set_show_stats NOTIFY uiChanged)
    Q_PROPERTY(bool showHelp READ show_help WRITE set_show_help NOTIFY uiChanged)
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
    nitid_app::Player& player() { return *player_; }

    // Render thread, once per frame (QQuickWindow::beforeRendering): queued commands, then the frame into `cmd`.
    void render(void* vk_command_buffer);

    // --- QML ---------------------------------------------------------------------------------------------------
    Q_INVOKABLE void act(const QString& action);     // an action by its keys.conf name ("pause", "record", ...)
    Q_INVOKABLE bool key(int qt_key, bool auto_repeat);  // a key press; false if no action uses it
    Q_INVOKABLE void seek(double seconds);
    Q_INVOKABLE void setVolume(double gain);         // 0..2
    Q_INVOKABLE void setMuted(bool muted);
    Q_INVOKABLE void setAudioDelayMs(double ms);
    Q_INVOKABLE void setCompareSplit(double split);  // 0..1
    Q_INVOKABLE void openFile(const QUrl& file);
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

    QVariantMap state() const { return state_; }
    QVariantMap settings() const { return settings_; }
    QVariantList layers() const { return layers_; }
    QVariantMap caps() const { return caps_; }
    QVariantList key_list() const;
    QString keys_path() const;
    QStringList presets() const { return presets_; }
    QString preset_dir() const;
    bool ui_visible() const { return ui_visible_; }
    bool show_settings() const { return show_settings_; }
    bool show_stats() const { return show_stats_; }
    bool show_help() const { return show_help_; }
    bool fullscreen() const { return fullscreen_; }
    void set_show_settings(bool v);
    void set_show_stats(bool v);
    void set_show_help(bool v);

signals:
    void stateChanged();
    void presetsChanged();
    void uiChanged();
    void notice(const QString& text);
    void presetMessage(const QString& text);
    void openFileRequested();
    void openLutRequested();

private:
    using Command = std::function<void(nitid_app::Player&)>;
    void post(Command c);                         // GUI thread -> render thread
    void on_gui(std::function<void()> f);          // any thread -> GUI thread
    void app_action(nitid_app::Action a);          // GUI thread
    void edit_settings(std::function<void(nitid::Settings&)> f);  // a settings change, applied on the render thread
    void take_snapshot();                          // render thread
    void update_properties();                      // GUI thread, from the latest snapshot
    void fit_window(const nitid::SourceInfo& src); // GUI thread, first file only

    struct Snapshot;
    nitid_app::AppOptions opts_;
    std::unique_ptr<nitid_app::Player> player_;
    nitid_app::KeyMap keys_;  // GUI thread's copy (the player's, after keys.conf)
    QQuickView* view_ = nullptr;

    std::mutex mutex_;  // guards commands_ and snapshot_
    std::vector<Command> commands_;
    std::unique_ptr<Snapshot> snapshot_;
    uint64_t snapshot_version_ = 0, shown_version_ = 0;
    QTimer timer_;
    std::atomic<bool> quitting_{false};
    std::atomic<bool> ui_visible_atomic_{true};  // read by the capture hook on the render thread

    QVariantMap state_, settings_, caps_;
    QVariantList layers_;
    QStringList presets_;
    bool ui_visible_ = true, show_settings_ = false, show_stats_ = false, show_help_ = false, fullscreen_ = false;
    bool shaped_ = false;
};

} // namespace nitid_qt
