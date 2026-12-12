#include "app.hpp"

#include "ui/overlay.hpp"

#include <nitid/version.hpp>

#include <SDL3/SDL.h>
#include <SDL3/SDL_vulkan.h>

#include <algorithm>
#include <print>

namespace nitid_app {

namespace {

// Keys that repeat while held (seeking, volume); everything else acts once per press.
bool repeats(Action a)
{
    switch (a) {
        case Action::SeekBack:
        case Action::SeekForward:
        case Action::VolumeUp:
        case Action::VolumeDown:
        case Action::AudioEarlier:
        case Action::AudioLater: return true;
        default: return false;
    }
}

} // namespace

App::App(AppOptions options)
{
    Player::Hooks hooks;
    hooks.app_action = [this](Action a) { app_action(a); };
    hooks.notice = [this](const std::string& text) { ui_.notice(text, player_->now()); };
    hooks.title_changed = [this] { update_title(); };
    hooks.file_opened = [this](const nitid::SourceInfo& src) { fit_window(src); };
    player_ = std::make_unique<Player>(std::move(options), std::move(hooks));
    player_->enable_mpris("Nitid", "nitid");
}

App::~App()
{
    overlay_.reset();  // ImGui's Vulkan objects before the engine's device
    player_.reset();   // the engine, before the window goes away
    if (window_) SDL_DestroyWindow(window_);
    SDL_Quit();
}

void App::sync_display()
{
    int w = 0, h = 0;
    SDL_GetWindowSizeInPixels(window_, &w, &h);
    player_->engine().resize_window(uint32_t(std::max(1, w)), uint32_t(std::max(1, h)));
    const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(SDL_GetDisplayForWindow(window_));
    if (dm && dm->refresh_rate > 1) player_->engine().set_refresh_rate(dm->refresh_rate);
}

void App::fit_window(const nitid::SourceInfo& src)
{
    const auto& o = player_->options();
    if (!shaped_ && !fullscreen_ && (o.width <= 0 || o.height <= 0)) {
        // Re-shape the window to the video's aspect ratio within 80% of the screen (first video only).
        SDL_Rect usable{0, 0, 1280, 720};
        SDL_GetDisplayUsableBounds(SDL_GetDisplayForWindow(window_), &usable);
        double s = std::min(usable.w * 0.8 / src.width, usable.h * 0.8 / src.height);
        SDL_SetWindowSize(window_, int(src.width * s), int(src.height * s));
        SDL_SyncWindow(window_);
        sync_display();
    }
    shaped_ = true;
}

void App::show_open_dialog(FileKind kind)
{
    static const SDL_DialogFileFilter videos[] = {
        {"Videos", "mp4;mkv;webm;mov;m4v;avi;ts;m2ts;mts;flv;wmv;mpg;mpeg;ogv"},
        {"All files", "*"},
    };
    static const SDL_DialogFileFilter luts[] = {{"3D LUTs (.cube)", "cube"}, {"All files", "*"}};
    static const SDL_DialogFileFilter subs[] = {{"Subtitles", "srt;ass;ssa;vtt;sub;sup;idx"}, {"All files", "*"}};
    dialog_kind_ = kind;
    SDL_ShowOpenFileDialog(
        [](void* self, const char* const* files, int) {
            // May run on another thread: hand the path to the main loop as an event.
            if (!files || !files[0]) return;
            SDL_Event e{};
            e.type = static_cast<App*>(self)->dialog_event_;
            e.user.data1 = SDL_strdup(files[0]);
            SDL_PushEvent(&e);
        },
        this, window_, kind == FileKind::Lut ? luts : kind == FileKind::Subtitle ? subs : videos, 2, nullptr, false);
}

void App::update_title()
{
    if (window_) SDL_SetWindowTitle(window_, player_->title().c_str());
}

void App::app_action(Action a)
{
    switch (a) {
        case Action::Quit: running_ = false; break;
        case Action::OpenFile: show_open_dialog(FileKind::Video); break;
        case Action::ToggleUi: ui_.state().visible = !ui_.state().visible; break;
        case Action::ToggleStatsPanel: ui_.state().show_stats = !ui_.state().show_stats; break;
        case Action::ToggleSettingsPanel: ui_.state().show_settings = !ui_.state().show_settings; break;
        case Action::ToggleSubtitlePanel: ui_.state().show_subtitles = !ui_.state().show_subtitles; break;
        case Action::ShowHelp: ui_.state().show_help = !ui_.state().show_help; break;
        case Action::TogglePlaylistPanel: ui_.state().show_playlist = !ui_.state().show_playlist; break;
        case Action::ToggleFullscreen:
            fullscreen_ = !fullscreen_;
            SDL_SetWindowFullscreen(window_, fullscreen_);
            break;
        default: break;
    }
}

int App::run()
{
    // Wayland app id / X11 class "nitid": matches nitid.desktop, so the desktop shows its icon for the window
    SDL_SetAppMetadata("Nitid", std::string(nitid::version()).c_str(), "nitid");
    if (!SDL_Init(SDL_INIT_VIDEO)) {
        std::println(stderr, "SDL_Init failed: {}", SDL_GetError());
        return 1;
    }
    dialog_event_ = SDL_RegisterEvents(1);
    player_->load_keys();  // after SDL_Init: key names need it
    ui_.set_keys(&player_->keys());

    // Engine first (no window yet): its Vulkan instance needs SDL's surface extensions.
    Uint32 n = 0;
    const char* const* exts = SDL_Vulkan_GetInstanceExtensions(&n);
    nitid::Engine& engine = player_->create_engine(std::vector<std::string>(exts, exts + n));
    const auto& o = player_->options();

    // Window: requested size, or 80% of the screen (re-shaped to the video once one is open).
    SDL_DisplayID display = SDL_GetPrimaryDisplay();
    SDL_Rect usable{0, 0, 1280, 720};
    SDL_GetDisplayUsableBounds(display, &usable);
    int w = o.width, h = o.height;
    if (w <= 0 || h <= 0) w = int(usable.w * 0.8), h = int(usable.h * 0.8);
    window_ = SDL_CreateWindow("Nitid", w, h, SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY);
    if (!window_) {
        std::println(stderr, "SDL_CreateWindow failed: {}", SDL_GetError());
        return 1;
    }
    int pw = 0, ph = 0;
    SDL_GetWindowSizeInPixels(window_, &pw, &ph);
    const SDL_DisplayMode* dm = SDL_GetCurrentDisplayMode(display);
    nitid::WindowTarget target;
    target.create_surface = [this](VkInstance instance) {
        VkSurfaceKHR s = VK_NULL_HANDLE;
        return SDL_Vulkan_CreateSurface(window_, instance, nullptr, &s) ? s : VK_NULL_HANDLE;
    };
    target.width = uint32_t(pw);
    target.height = uint32_t(ph);
    target.refresh_hz = dm && dm->refresh_rate > 1 ? dm->refresh_rate : 60;
    engine.attach_window(target);
    player_->configure_engine();

    overlay_ = std::make_unique<Overlay>(window_, engine);
    ui_.state().visible = o.ui == 1 || (o.ui == -1 && o.capture_at.empty());
    for (const auto& p : o.test_panels) {
        if (p == "settings") ui_.state().show_settings = true;
        if (p == "subtitles") ui_.state().show_subtitles = true;
        if (p == "stats") ui_.state().show_stats = true;
        if (p == "help") ui_.state().show_help = true;
        if (p == "playlist") ui_.state().show_playlist = true;
    }

    if (o.fullscreen) app_action(Action::ToggleFullscreen);
    player_->start();
    SDL_SyncWindow(window_);
    sync_display();

    uint64_t media_seen = ~uint64_t(0);
    while (running_) {
        const double now = player_->now();
        std::vector<std::string> dropped;  // files dropped together arrive as one event each
        SDL_Event ev;
        while (SDL_PollEvent(&ev)) {
            overlay_->process_event(ev);
            if (ev.type == dialog_event_) {
                auto* path = static_cast<char*>(ev.user.data1);
                if (dialog_kind_ == FileKind::Lut) player_->set_lut(path);
                else if (dialog_kind_ == FileKind::Subtitle) player_->load_subtitle(path);
                else player_->open_file(path);
                SDL_free(path);
                continue;
            }
            switch (ev.type) {
                case SDL_EVENT_QUIT: running_ = false; break;
                case SDL_EVENT_KEY_DOWN:
                    if (overlay_->wants_keyboard()) break;
                    if (auto a = player_->keys().action_for(ev.key.key); a && (!ev.key.repeat || repeats(*a))) player_->dispatch(*a);
                    break;
                case SDL_EVENT_MOUSE_MOTION: ui_.note_mouse_activity(now); break;
                case SDL_EVENT_MOUSE_BUTTON_DOWN:
                    ui_.note_mouse_activity(now);
                    if (ev.button.button == SDL_BUTTON_LEFT && ev.button.clicks == 2 && !overlay_->wants_mouse())
                        app_action(Action::ToggleFullscreen);
                    break;
                case SDL_EVENT_DROP_FILE:
                    if (ev.drop.data) dropped.emplace_back(ev.drop.data);
                    break;
                case SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED:
                case SDL_EVENT_WINDOW_DISPLAY_CHANGED: sync_display(); break;
                default: break;
            }
        }
        if (!running_) break;
        if (!dropped.empty()) {
            // A subtitle file goes with the video playing; several videos become the playlist (0.13).
            if (dropped.size() == 1 && Player::is_subtitle_file(dropped[0]) && player_->has_source()) player_->load_subtitle(dropped[0]);
            else player_->open_files(dropped);
        }
        if (player_->media_version() != media_seen) {
            media_seen = player_->media_version();
            ui_.set_media(player_->playlist(), player_->playlist_index(), player_->audio_tracks(), player_->audio_track(), player_->chapters());
        }

        // On-screen controls for this frame.
        overlay_->begin_frame();
        ui_.set_camera_status(player_->camera_note(), player_->camera_pending());
        ui_.set_subtitles(player_->subtitle_tracks(), player_->subtitle(), player_->subtitle_style(), player_->subtitle_languages());
        UiActions ua = ui_.draw(engine, player_->settings(), player_->source(), player_->ended(), fullscreen_, now, player_->error());
        overlay_->end_frame();
        if (ua.settings_changed) player_->apply_settings();
        if (ua.open_file) show_open_dialog(FileKind::Video);
        if (ua.open_lut) show_open_dialog(FileKind::Lut);
        if (ua.capture_screen) player_->open_live("");
        if (ua.toggle_fullscreen) app_action(Action::ToggleFullscreen);
        if (ua.toggle_record) player_->toggle_record();
        if (ua.toggle_camera) player_->toggle_camera();
        if (ua.set_speed > 0) player_->set_speed(ua.set_speed);
        if (ua.play_index >= 0) player_->play_index(ua.play_index);
        if (ua.step_file) player_->step_file(ua.step_file);
        if (ua.select_audio >= 0) player_->select_audio_track(ua.select_audio);
        if (ua.seek_chapter >= 0) player_->seek_chapter(ua.seek_chapter);
        if (ua.select_subtitle >= -1) player_->select_subtitle(ua.select_subtitle);
        if (ua.open_subtitle) show_open_dialog(FileKind::Subtitle);
        if (ua.subtitle_style_changed) player_->set_subtitle_style(ui_.subtitle_style());
        if (ua.subtitle_languages_changed) player_->set_subtitle_languages(ui_.subtitle_languages());
        if (fullscreen_ && !ui_.controls_shown()) SDL_HideCursor();
        else SDL_ShowCursor();

        player_->before_render();
        if (!player_->after_render(engine.render_frame())) break;
    }
    player_->finish();
    return 0;
}

} // namespace nitid_app
