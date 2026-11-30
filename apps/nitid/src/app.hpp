#pragma once

// The ImGui player: owns the SDL window and the on-screen controls (Dear ImGui), and drives the shared player
// logic (apps/core: Player) once per display refresh.
#include "app_options.hpp"
#include "player.hpp"
#include "ui/player_ui.hpp"

#include <cstdint>
#include <memory>
#include <string>

struct SDL_Window;

namespace nitid_app {

class Overlay;

class App {
public:
    explicit App(AppOptions options);
    ~App();
    int run();

private:
    void app_action(Action a);  // the actions Player hands back: quit, file dialog, fullscreen, panels
    enum class FileKind { Video, Lut, Subtitle };
    void show_open_dialog(FileKind kind);
    void fit_window(const nitid::SourceInfo& src);
    void update_title();
    void sync_display();

    SDL_Window* window_ = nullptr;
    std::unique_ptr<Player> player_;
    std::unique_ptr<Overlay> overlay_;
    PlayerUi ui_;
    bool shaped_ = false;        // window already fitted to a video
    uint32_t dialog_event_ = 0;  // SDL user event carrying a file chosen in the dialog
    FileKind dialog_kind_ = FileKind::Video;  // what the open dialog is choosing
    bool running_ = true;
    bool fullscreen_ = false;
};

} // namespace nitid_app
