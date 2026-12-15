#include "bridge.hpp"

#include "qt_keys.hpp"
#include "stats_text.hpp"

#include <QGuiApplication>
#include <QRegularExpression>
#include <QQuickView>
#include <QScreen>
#include <QVulkanFunctions>
#include <QVulkanInstance>

#include <vulkan/vulkan.h>

#include <algorithm>
#include <cmath>
#include <filesystem>
#include <format>
#include <optional>
#include <print>

namespace nitid_qt {

using nitid_app::Action;
using nitid_app::Player;

struct Bridge::Snapshot {
    bool has_source = false, live = false, ended = false, paused = false;
    double position = 0, duration = 0;
    bool has_audio = false;
    std::string audio, source_name, error, codec, decoder;
    uint32_t src_w = 0, src_h = 0;
    double src_fps = 0;
    std::vector<nitid::SubtitleTrack> sub_tracks;
    int sub_selected = -1;
    std::vector<std::string> sub_langs;
    std::string camera_note;  // Player::camera_note()
    bool camera_pending = false;
    Edited edited;
    uint64_t seq = 0;  // the last command applied before it was taken
    nitid::Stats stats;
};

namespace {

QString q(const std::string& s) { return QString::fromStdString(s); }

// Keys that repeat while held (seeking, volume); everything else acts once per press (as in nitid).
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

bool is_app_action(Action a)
{
    switch (a) {
        case Action::Quit:
        case Action::OpenFile:
        case Action::ToggleUi:
        case Action::ToggleStatsPanel:
        case Action::ToggleSettingsPanel:
        case Action::ToggleSubtitlePanel:
        case Action::ShowHelp:
        case Action::TogglePlaylistPanel:
        case Action::ToggleFullscreen: return true;
        default: return false;
    }
}

} // namespace

Bridge::Bridge(nitid_app::AppOptions options, QObject* parent) : QObject(parent), opts_(std::move(options))
{
    Player::Hooks hooks;
    hooks.app_action = [this](Action a) { on_gui([this, a] { app_action(a); }); };
    hooks.notice = [this](const std::string& text) { on_gui([this, t = q(text)] { emit notice(t); }); };
    hooks.title_changed = [this] {
        on_gui([this, t = q(player_->title())] {
            if (view_ && view_->title() != t) view_->setTitle(t);
        });
    };
    hooks.file_opened = [this](const nitid::SourceInfo& src) { on_gui([this, src] { fit_window(src); }); };
    hooks.capture_window = [this](const std::string& path) {
        if (!ui_visible_atomic_) return false;  // no controls on screen: the engine saves the picture (exact frame)
        on_gui([this, path] {
            if (view_ && view_->grabWindow().save(q(path), "PPM")) std::println("saved window image to {}", path);
        });
        return true;
    };
    player_ = std::make_unique<Player>(opts_, std::move(hooks));
    player_->enable_mpris("Nitid Qt", "nitid-qt");
    ui_visible_ = opts_.ui == 1 || (opts_.ui == -1 && opts_.capture_at.empty());
    ui_visible_atomic_ = ui_visible_;
    for (const auto& p : opts_.test_panels) {
        if (p == "settings") show_settings_ = true;
        if (p == "subtitles") show_subtitles_ = true;
        if (p == "stats") show_stats_ = true;
        if (p == "help") show_help_ = true;
        if (p == "playlist") show_playlist_ = true;
    }
    snapshot_ = std::make_unique<Snapshot>();
    timer_.setInterval(33);
    connect(&timer_, &QTimer::timeout, this, &Bridge::update_properties);
    timer_.start();
    refreshPresets();
}

Bridge::~Bridge() { stop_hidden_renderer(); }

nitid::Engine& Bridge::create_engine(const std::vector<std::string>& instance_extensions, uint32_t width, uint32_t height,
                                     double refresh_hz)
{
    player_->load_keys();
    keys_ = player_->keys();
    nitid::Engine& engine = player_->create_engine(instance_extensions);
    nitid::TextureTarget target;
    target.width = width;
    target.height = height;
    target.refresh_hz = refresh_hz > 1 ? refresh_hz : 60;
    engine.attach_texture_output(target);
    player_->configure_engine();

    const auto& c = engine.capabilities();
    caps_ = {{"gpu", q(c.gpu_name)},
             {"superRes", c.super_res},
             {"frameGen", c.frame_gen},
             {"vfxError", q(c.vfx_error)},
             {"dlssSuperRes", c.dlss_super_res},
             {"dlssFrameGen", c.dlss_frame_gen},
             {"dlssMaxMultiplier", c.dlss_max_multiplier},
             {"dlssError", q(c.dlss_error)},
             {"dlss5", c.dlss5},
             {"dlss5Error", q(c.dlss5_error)},
             {"dlss5Proton", q(c.dlss5_proton)},
             {"maxLayers", nitid::kMaxDlss5Layers}};
    take_snapshot();  // the QML starts with real values, not undefined ones
    update_properties();
    gui_ = snapshot_->edited;
    settings_dirty_ = controls_dirty_ = subs_dirty_ = true;
    flush_edits();
    return engine;
}

void Bridge::set_view(QQuickView* view)
{
    view_ = view;
    if (opts_.fullscreen) app_action(Action::ToggleFullscreen);
}

void Bridge::start()
{
    player_->start();
    take_snapshot();
    update_properties();
}

void Bridge::finish()
{
    quitting_ = true;
    player_->finish();
}

// --- threads --------------------------------------------------------------------------------------------------------

void Bridge::post(std::function<void(Player&)> run, bool edits_settings)
{
    std::lock_guard lock(mutex_);
    commands_.push_back({++posted_seq_, edits_settings, std::move(run)});
}

void Bridge::on_gui(std::function<void()> f) { QMetaObject::invokeMethod(this, std::move(f), Qt::QueuedConnection); }

void Bridge::render(void* vk_command_buffer)
{
    // The time Qt last drew, at the start and the end of its frame: a slow frame (loading AI models) isn't "hidden".
    last_qt_render_ = std::chrono::steady_clock::now().time_since_epoch().count();
    std::lock_guard lock(render_mutex_);
    render_locked(static_cast<VkCommandBuffer>(vk_command_buffer));
    last_qt_render_ = std::chrono::steady_clock::now().time_since_epoch().count();
}

void Bridge::start_hidden_renderer(QVulkanInstance* instance, const nitid::VulkanDevice& device, double refresh_hz)
{
    vk_ = instance->deviceFunctions(device.device);
    vk_device_ = device;
    VkCommandPoolCreateInfo pci{};
    pci.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = device.queue_family;
    VkCommandBufferAllocateInfo cai{};
    cai.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
    cai.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
    cai.commandBufferCount = 1;
    VkFenceCreateInfo fci{};
    fci.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
    if (vk_->vkCreateCommandPool(device.device, &pci, nullptr, &hidden_pool_) != VK_SUCCESS ||
        (cai.commandPool = hidden_pool_, vk_->vkAllocateCommandBuffers(device.device, &cai, &hidden_cmd_) != VK_SUCCESS) ||
        vk_->vkCreateFence(device.device, &fci, nullptr, &hidden_fence_) != VK_SUCCESS) {
        std::println(stderr, "nitid-qt: can't set up rendering while the window is hidden (Vulkan); playback pauses then");
        stop_hidden_renderer();
        return;
    }
    last_qt_render_ = std::chrono::steady_clock::now().time_since_epoch().count();
    hidden_thread_ = std::thread([this, period = 1.0 / std::max(refresh_hz, 24.0)] { hidden_renderer_loop(period); });
}

void Bridge::stop_hidden_renderer()
{
    hidden_stop_ = true;
    if (hidden_thread_.joinable()) hidden_thread_.join();
    if (!vk_) return;
    if (hidden_fence_) vk_->vkDestroyFence(vk_device_.device, hidden_fence_, nullptr);
    if (hidden_pool_) vk_->vkDestroyCommandPool(vk_device_.device, hidden_pool_, nullptr);  // frees hidden_cmd_
    hidden_fence_ = VK_NULL_HANDLE;
    hidden_pool_ = VK_NULL_HANDLE;
    hidden_cmd_ = VK_NULL_HANDLE;
    vk_ = nullptr;
}

void Bridge::hidden_renderer_loop(double period_s)
{
    using clock = std::chrono::steady_clock;
    const auto period = std::chrono::duration_cast<clock::duration>(std::chrono::duration<double>(period_s));
    const auto qt_gone = std::chrono::milliseconds(200);  // Qt hasn't drawn for this long: it stopped
    bool hidden = false;
    auto next = clock::now();
    while (!hidden_stop_) {
        next += period;
        if (const auto now = clock::now(); next < now - period) next = now;  // fell behind: don't catch up in a burst
        std::this_thread::sleep_until(next);
        std::unique_lock lock(render_mutex_);  // checked with the lock held: Qt may have just drawn
        if (quitting_ || hidden_stop_) break;
        if (clock::now() - clock::time_point(clock::duration(last_qt_render_.load())) < qt_gone) {
            if (hidden) std::println("Window drawn again");
            hidden = false;
            continue;
        }
        if (!hidden) std::println("Window not drawn (minimized or hidden): playing on");
        hidden = true;
        // One frame into our own command buffer, submitted and finished before the lock is released.
        vk_->vkResetCommandBuffer(hidden_cmd_, 0);
        VkCommandBufferBeginInfo bi{};
        bi.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vk_->vkBeginCommandBuffer(hidden_cmd_, &bi);
        render_locked(hidden_cmd_);
        vk_->vkEndCommandBuffer(hidden_cmd_);
        VkSubmitInfo si{};
        si.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
        si.commandBufferCount = 1;
        si.pCommandBuffers = &hidden_cmd_;
        if (vk_->vkQueueSubmit(vk_device_.queue, 1, &si, hidden_fence_) == VK_SUCCESS) {
            vk_->vkWaitForFences(vk_device_.device, 1, &hidden_fence_, VK_TRUE, 2'000'000'000);
            vk_->vkResetFences(vk_device_.device, 1, &hidden_fence_);
        }
    }
}

void Bridge::render_locked(VkCommandBuffer vk_command_buffer)
{
    if (quitting_) return;
    try {
        render_frame(vk_command_buffer);
    } catch (const std::exception& e) {  // the engine can't go on (the GPU or its driver failed): quit, main() says why
        fatal_error_ = e.what();
        if (!quitting_.exchange(true)) on_gui([] { QGuiApplication::quit(); });
    }
}

void Bridge::render_frame(VkCommandBuffer vk_command_buffer)
{
    std::vector<Command> cmds;
    {
        std::lock_guard lock(mutex_);
        cmds.swap(commands_);
    }
    // Settings edits (a slider sends one per mouse move) go to the engine once, before the next other command.
    bool unapplied = false;
    for (auto& c : cmds) {
        if (unapplied && !c.edits_settings) player_->apply_settings(), unapplied = false;
        c.run(*player_);
        unapplied |= c.edits_settings;
        applied_seq_ = c.seq;
    }
    if (unapplied) player_->apply_settings();
    player_->before_render();
    const bool playing = player_->engine().render_texture_frame(vk_command_buffer);
    if (!player_->after_render(playing) && !quitting_.exchange(true)) on_gui([] { QGuiApplication::quit(); });
    take_snapshot();
}

void Bridge::take_snapshot()
{
    auto s = std::make_unique<Snapshot>();
    nitid::Engine& e = player_->engine();
    const nitid::SourceInfo* src = player_->source();
    s->has_source = src != nullptr;
    if (src) {
        s->live = src->live;
        s->duration = src->duration_s;
        s->has_audio = src->has_audio;
        s->audio = src->audio;
        s->source_name = src->name;
        s->codec = src->codec;
        s->decoder = src->decoder;
        s->src_w = src->width;
        s->src_h = src->height;
        s->src_fps = src->fps;
    }
    s->ended = player_->ended();
    s->paused = e.paused();
    s->position = e.position();
    s->error = player_->error();
    s->camera_note = player_->camera_note();
    s->camera_pending = player_->camera_pending();
    s->edited.volume = e.volume();
    s->edited.muted = e.muted();
    s->edited.audio_delay = e.audio_delay();
    s->edited.split = e.compare_split();
    s->edited.speed = e.speed();
    s->edited.settings = player_->settings();
    s->edited.subs = player_->subtitle_style();
    s->sub_tracks = player_->subtitle_tracks();
    s->sub_selected = player_->subtitle();
    s->sub_langs = player_->subtitle_languages();
    s->seq = applied_seq_;
    s->stats = e.stats();
    std::optional<Media> media;
    if (player_->media_version() != media_written_) {
        media_written_ = player_->media_version();
        media = Media{media_written_, player_->playlist(), player_->playlist_index(), player_->audio_tracks(), player_->audio_track(),
                      player_->chapters()};
    }
    std::lock_guard lock(mutex_);
    snapshot_ = std::move(s);
    ++snapshot_version_;
    if (media) media_ = std::move(*media);
}

// --- GUI side --------------------------------------------------------------------------------------------------------

void Bridge::update_properties()
{
    std::unique_ptr<Snapshot> s;
    std::optional<Media> media;
    bool current = false;  // the render thread has run every command queued so far
    {
        std::lock_guard lock(mutex_);
        if (snapshot_version_ == shown_version_) return;
        shown_version_ = snapshot_version_;
        s = std::make_unique<Snapshot>(*snapshot_);
        current = s->seq == posted_seq_;
        if (media_.version != media_shown_) media = media_;
    }
    if (media) {
        media_shown_ = media->version;
        QVariantList files, audio, chapters;
        for (const auto& f : media->playlist)
            files.append(QVariantMap{{"name", q(std::filesystem::path(f).filename().string())}, {"path", q(f)}});
        QString audio_label;
        for (const auto& t : media->audio) {
            const QString label = q(nitid::audio_track_label(t));
            audio.append(QVariantMap{{"id", t.id}, {"label", label}});
            if (t.id == media->audio_selected) audio_label = label;
        }
        for (int i = 0; i < int(media->chapters.size()); ++i)
            chapters.append(QVariantMap{{"start", media->chapters[size_t(i)].start_s},
                                        {"time", clockText(media->chapters[size_t(i)].start_s)},
                                        {"label", q(nitid::chapter_label(media->chapters, i))}});
        chapters_ = media->chapters;
        media_props_ = {{"playlist", files},       {"index", media->index},       {"audioTracks", audio},
                        {"audioTrack", media->audio_selected}, {"audioLabel", audio_label}, {"chapters", chapters}};
        emit mediaChanged();
    }
    // Changes made elsewhere (keys, presets, the engine) come in from the snapshot; while commands are still queued
    // it is older than the GUI's copy.
    if (current) {
        const Edited& e = s->edited;
        const bool settings = e.settings != gui_.settings;
        const bool controls = e.volume != gui_.volume || e.muted != gui_.muted || e.audio_delay != gui_.audio_delay ||
                              e.split != gui_.split || e.speed != gui_.speed;
        const bool subs = !(e.subs == gui_.subs);
        if (settings || controls || subs) {
            gui_ = e;
            edited(settings, controls, subs);
        }
        if (s->sub_selected != sub_selected_ || s->sub_langs != sub_langs_) {
            sub_selected_ = s->sub_selected;
            sub_langs_ = s->sub_langs;
            edited(false, false, true);
        }
    }
    {
        // The track list changes only when a file opens or a subtitle file is loaded.
        bool same = s->sub_tracks.size() == sub_tracks_.size();
        for (size_t i = 0; same && i < sub_tracks_.size(); ++i)
            same = s->sub_tracks[i].id == sub_tracks_[i].id && s->sub_tracks[i].path == sub_tracks_[i].path &&
                   s->sub_tracks[i].codec == sub_tracks_[i].codec;
        if (!same) {
            sub_tracks_ = s->sub_tracks;
            edited(false, false, true);
        }
    }
    const nitid::Stats& st = s->stats;
    const nitid::Settings& cfg = s->edited.settings;

    // Status texts, worded as in nitid's settings panel.
    auto f2 = [](double v) { return std::format("{:.2f}", v); };
    std::string ups = st.upscaler_active
                          ? std::format("{}x{} -> {}x{}{}, {} ms per frame", st.source_width, st.source_height, st.work_width,
                                        st.work_height, st.upscaler_mode.empty() ? "" : " (" + st.upscaler_mode + ")",
                                        f2(st.avg.upscale_ms))
                          : "Not running: " + st.upscaler_note;
    std::string cleanup = st.cleanup_active ? f2(st.avg.upscale_ms) + " ms per frame" : "Not running: " + st.cleanup_note;
    std::string enhance;
    if (st.enhance_active) {
        std::string layers;
        if (st.enhance_layers > 1)
            for (int i = 0; i < cfg.dlss5_layer_count && i < nitid::kMaxDlss5Layers; ++i)
                if (cfg.dlss5_layers[size_t(i)].enabled)
                    layers += std::format("{}layer {} {:.2f} ms", layers.empty() ? "; " : ", ", i + 1,
                                          st.avg.enhance_layer_gpu_ms[size_t(i)]);
        enhance = std::format("{}x{}{}, {:.2f} ms per frame (DLSS 5 {:.2f} ms on the GPU{})",
                              st.enhance_before_upscale ? st.source_width : st.work_width,
                              st.enhance_before_upscale ? st.source_height : st.work_height,
                              st.enhance_before_upscale ? " (before upscaling)" : "", st.avg.enhance_ms, st.avg.enhance_gpu_ms, layers);
    } else {
        enhance = st.enhance_note.empty() ? "Not running" : st.enhance_note;
    }
    std::string adjust = st.adjust_active ? std::format("{:.2f} ms per frame{}", st.avg.adjust_ms, st.adjust_note.empty() ? "" : "; " + st.adjust_note)
                                          : st.adjust_note;
    std::string fg = st.frame_gen_active
                         ? std::format("{:.2f} ms per generated frame{}, {:.0f} fps on screen", st.avg.frame_gen_ms,
                                       st.frame_gen_multiplier > 0 ? std::format(" ({}x)", st.frame_gen_multiplier) : "", st.output_fps)
                         : (cfg.frame_gen != nitid::FrameGen::Off ? "Not running: " + st.frame_gen_note : "");
    std::string live = st.live ? std::format("{} | {:.0f} ms from capture to screen", st.capture_status, st.live_latency_ms) : "";
    std::string sound = st.audio_active ? std::format("In sync within {:+.1f} ms (speaker delay {:.0f} ms)", st.av_sync_ms, st.audio_latency_ms) : "";
    std::string record = st.recording ? std::format("{:.0f} s, {} frames: {}", st.record_s, st.record_frames, st.record_path) : "";
    std::string camera = st.camera_active ? std::format("{}: {} frames sent", st.camera_device, st.camera_frames) : s->camera_note;

    QStringList stat_lines;
    if (s->has_source) {
        stat_lines << q(s->source_name)
                   << q(std::format("{} {}x{} @ {:.3f} fps, {}", s->codec, s->src_w, s->src_h, s->src_fps, s->decoder)) << ""
                   << q(std::format("Work size   {}x{}   window {}x{}", st.work_width, st.work_height, st.output_width, st.output_height))
                   << q(std::format("Upscaler    {}", st.upscaler_active ? nitid::upscaling_name(cfg) : "off"))
                   << q(std::format("Frame gen   {}", st.frame_gen_active ? "on" : "off"))
                   << q(std::format("Display     {:.1f} fps of {:.0f} Hz, {} missed refreshes", st.output_fps, st.display_hz, st.missed_refreshes))
                   << q(std::format("Frames      {} shown, {} generated, {} skipped, {} scene cuts", st.output_frames, st.generated_frames,
                                    st.skipped_frames, st.scene_cuts))
                   << ""
                   << q(std::format("Decode + colour (per video frame)       {:6.2f} ms", st.avg.decode_ms))
                   << q(std::format("Upload                                  {:6.2f} ms", st.avg.upload_ms))
                   << q(std::format("Upscale                                 {:6.2f} ms", st.avg.upscale_ms))
                   << q(std::format("Frame generation (per generated frame)  {:6.2f} ms", st.avg.frame_gen_ms))
                   << q(std::format("Copy to window                          {:6.2f} ms", st.avg.output_ms))
                   << q(std::format("Present to screen (estimate)            {:6.2f} ms", st.display_latency_ms)) << "";
        if (st.audio_active)
            stat_lines << q(std::format("Sound       A/V {:+.1f} ms (max {:.1f}), speed {:.4f}, {} resyncs, speaker delay {:.0f} ms", st.av_sync_ms,
                                        st.av_sync_max_ms, st.audio_speed, st.audio_resyncs, st.audio_latency_ms));
        else
            stat_lines << q("Sound       " + s->audio);
    }

    state_ = {{"hasSource", s->has_source},
              {"live", s->live},
              {"ended", s->ended},
              {"paused", s->paused},
              {"playing", s->has_source && !s->paused && !s->ended},
              {"position", s->position},
              {"duration", s->duration},
              {"hasAudio", s->has_audio},
              {"audio", q(s->audio)},
              {"sourceName", q(s->source_name)},
              {"error", q(s->error)},
              {"recording", st.recording},
              {"recordS", st.record_s},
              {"recordPath", q(st.record_path)},
              {"cameraActive", st.camera_active},
              {"cameraPending", s->camera_pending},
              {"captureStatus", q(st.capture_status)},
              {"captureFailed", st.capture_failed},
              {"captureFps", st.capture_fps},
              {"liveLatencyMs", st.live_latency_ms},
              {"displayHz", st.display_hz},
              {"videoX", st.video_x},
              {"videoY", st.video_y},
              {"videoW", st.video_w},
              {"videoH", st.video_h},
              {"upscalerText", q(ups)},
              {"cleanupText", q(cleanup)},
              {"enhanceText", q(enhance)},
              {"adjustText", q(adjust)},
              {"frameGenText", q(fg)},
              {"liveText", q(live)},
              {"soundText", q(sound)},
              {"recordText", q(record)},
              {"cameraText", q(camera)},
              {"chapter", nitid::chapter_at(chapters_, s->position)},
              {"statsLines", stat_lines}};

    emit stateChanged();
}

void Bridge::edited(bool settings, bool controls, bool subs)
{
    settings_dirty_ |= settings;
    controls_dirty_ |= controls;
    subs_dirty_ |= subs;
    if (!flush_pending_ && (settings_dirty_ || controls_dirty_ || subs_dirty_)) {
        flush_pending_ = true;
        QMetaObject::invokeMethod(this, &Bridge::flush_edits, Qt::QueuedConnection);  // once for a burst of mouse moves
    }
}

void Bridge::flush_edits()
{
    flush_pending_ = false;
    if (controls_dirty_) {
        controls_dirty_ = false;
        controls_ = {{"compareSplit", gui_.split}, {"volume", gui_.volume}, {"muted", gui_.muted}, {"audioDelayMs", gui_.audio_delay * 1000},
                     {"speed", gui_.speed}, {"speedText", q(nitid_app::speed_text(gui_.speed))}};
        emit controlsChanged();
    }
    if (subs_dirty_) {
        subs_dirty_ = false;
        const nitid::SubtitleStyle& st = gui_.subs;
        auto hex = [](uint32_t c) { return QString::fromStdString(std::format("{:08X}", c)); };
        QVariantList tracks;
        QString current = "Off";
        for (const auto& t : sub_tracks_) {
            const QString label = q(nitid::subtitle_track_label(t));
            tracks.append(QVariantMap{{"id", t.id}, {"label", label}, {"bitmap", t.bitmap}});
            if (t.id == sub_selected_) current = label;
        }
        QStringList encodings;
        for (const auto& e : nitid::subtitle_encodings()) encodings << q(e);
        std::string langs;
        for (const auto& l : sub_langs_) langs += (langs.empty() ? "" : ", ") + l;
        subtitles_ = {{"tracks", tracks},
                      {"selected", sub_selected_},
                      {"current", current},
                      {"languages", q(langs)},
                      {"encodings", encodings},
                      {"visible", st.visible},
                      {"delayMs", std::round(st.delay_s * 1000)},
                      {"font", q(st.font)},
                      {"size", st.size},
                      {"bold", st.bold},
                      {"colour", hex(st.colour)},
                      {"outlineColour", hex(st.outline_colour)},
                      {"outline", st.outline},
                      {"shadow", st.shadow},
                      {"shadowColour", hex(st.shadow_colour)},
                      {"background", st.background},
                      {"backgroundColour", hex(st.background_colour)},
                      {"position", st.position},
                      {"useBlackBars", st.use_black_bars},
                      {"ownStyleForAss", st.own_style_for_ass},
                      {"encoding", q(st.encoding)},
                      {"burnIn", st.burn_in}};
        emit subtitlesChanged();
    }
    if (!settings_dirty_) return;
    settings_dirty_ = false;
    const nitid::Settings& g = gui_.settings;
    const nitid::Adjust& ad = g.adjust;
    settings_ = {{"upscaler", int(g.upscaler)},
                 {"vsrQuality", int(g.super_res_quality)},
                 {"dlssPreset", int(g.dlss_preset)},
                 {"sharpness", g.sharpness},
                 {"cleanup", int(g.cleanup)},
                 {"cleanupStrength", int(g.cleanup_strength)},
                 {"enhance", int(g.enhance)},
                 {"placement", int(g.dlss5_placement)},
                 {"frameGen", int(g.frame_gen)},
                 {"fgQuality", int(g.frame_gen_quality)},
                 {"dlssFgMode", int(g.dlss_frame_gen_mode)},
                 {"multiplier", g.frame_gen_multiplier},
                 {"sceneCuts", g.scene_cut_detection},
                 {"compare", g.compare},
                 {"liveMode", int(g.live_mode)},
                 {"aa", int(ad.anti_alias)},
                 {"sharpen", ad.sharpen},
                 {"brightness", ad.brightness},
                 {"contrast", ad.contrast},
                 {"saturation", ad.saturation},
                 {"gamma", ad.gamma},
                 {"temperature", ad.temperature},
                 {"lut", q(ad.lut)},
                 {"lutStrength", ad.lut_strength},
                 {"adjustDefault", ad == nitid::Adjust{}},
                 {"layerCount", std::clamp(g.dlss5_layer_count, 1, nitid::kMaxDlss5Layers)}};
    layers_.clear();
    for (int i = 0; i < std::clamp(g.dlss5_layer_count, 1, nitid::kMaxDlss5Layers); ++i) {
        const nitid::Dlss5Layer& l = g.dlss5_layers[size_t(i)];
        layers_.append(QVariantMap{{"enabled", l.enabled},
                                   {"style", int(l.style)},
                                   {"intensity", l.intensity},
                                   {"tone", l.local_tone},
                                   {"structure", l.local_structure},
                                   {"skin", l.skin},
                                   {"strength", l.strength},
                                   {"light", l.light},
                                   {"colour", l.colour}});
    }
    emit settingsChanged();
}

void Bridge::app_action(Action a)
{
    switch (a) {
        case Action::Quit:
            if (!quitting_.exchange(true)) QGuiApplication::quit();
            return;
        case Action::OpenFile: emit openFileRequested(); return;
        case Action::ToggleUi:
            ui_visible_ = !ui_visible_;
            ui_visible_atomic_ = ui_visible_;
            break;
        case Action::ToggleStatsPanel: show_stats_ = !show_stats_; break;
        case Action::ToggleSettingsPanel: show_settings_ = !show_settings_; break;
        case Action::ToggleSubtitlePanel: show_subtitles_ = !show_subtitles_; break;
        case Action::ShowHelp: show_help_ = !show_help_; break;
        case Action::TogglePlaylistPanel: show_playlist_ = !show_playlist_; break;
        case Action::ToggleFullscreen:
            fullscreen_ = !fullscreen_;
            if (view_) fullscreen_ ? view_->showFullScreen() : view_->showNormal();
            break;
        default: return;
    }
    emit uiChanged();
}

void Bridge::fit_window(const nitid::SourceInfo& src)
{
    if (!view_ || shaped_ || fullscreen_ || (opts_.width > 0 && opts_.height > 0)) {
        shaped_ = true;
        return;
    }
    // The window to the video's aspect ratio within 80% of the screen (first video only), as nitid does.
    const QRect usable = view_->screen() ? view_->screen()->availableGeometry() : QRect(0, 0, 1280, 720);
    const double s = std::min(usable.width() * 0.8 / src.width, usable.height() * 0.8 / src.height);
    view_->resize(int(src.width * s), int(src.height * s));
    shaped_ = true;
}

// --- QML calls -------------------------------------------------------------------------------------------------------

void Bridge::act(const QString& name)
{
    const std::string n = name.toStdString();
    for (const auto& info : nitid_app::actions())
        if (info.name == n) {
            if (is_app_action(info.action)) app_action(info.action);
            else post([a = info.action](Player& p) { p.dispatch(a); });
            return;
        }
    std::println(stderr, "nitid-qt: no action {}", n);
}

bool Bridge::key(int qt_key, bool auto_repeat)
{
    auto a = keys_.action_for(sdl_key(qt_key));
    if (!a) return false;
    if (auto_repeat && !repeats(*a)) return true;
    if (is_app_action(*a)) app_action(*a);
    else post([a = *a](Player& p) { p.dispatch(a); });
    return true;
}

void Bridge::seek(double s)
{
    post([s](Player& p) {
        if (p.has_source()) p.engine().seek(s);
    });
}

void Bridge::setVolume(double g)
{
    const float v = float(std::clamp(g, 0.0, 2.0));
    gui_.volume = v;
    edited(false, true);
    post([v](Player& p) { p.engine().set_volume(v); });
}

void Bridge::setMuted(bool m)
{
    gui_.muted = m;
    edited(false, true);
    post([m](Player& p) { p.engine().set_muted(m); });
}

void Bridge::setAudioDelayMs(double ms)
{
    gui_.audio_delay = ms / 1000;
    edited(false, true);
    post([ms](Player& p) { p.engine().set_audio_delay(ms / 1000); });
}

void Bridge::setCompareSplit(double v)
{
    const float split = float(std::clamp(v, 0.0, 1.0));
    gui_.split = split;
    edited(false, true);
    post([split](Player& p) { p.engine().set_compare_split(split); });
}

void Bridge::setSpeed(double v)
{
    const double speed = std::clamp(v, 0.25, 4.0);
    gui_.speed = speed;
    edited(false, true);
    post([speed](Player& p) { p.set_speed(speed); });
}

QVariantList Bridge::speed_steps() const
{
    QVariantList l;
    for (double v : Player::speed_steps()) l.append(QVariantMap{{"value", v}, {"text", q(nitid_app::speed_text(v))}});
    return l;
}

void Bridge::openFile(const QUrl& file)
{
    const std::string path = (file.isLocalFile() ? file.toLocalFile() : file.toString()).toStdString();
    if (path.empty()) return;
    // A subtitle file (dropped on the window) goes with the video playing; anything else opens as a video.
    post([path](Player& p) {
        if (Player::is_subtitle_file(path) && p.has_source()) p.load_subtitle(path);
        else p.open_file(path);
    });
}

void Bridge::openFiles(const QList<QUrl>& files)
{
    std::vector<std::string> paths;
    for (const QUrl& u : files) {
        const std::string path = (u.isLocalFile() ? u.toLocalFile() : u.toString()).toStdString();
        if (!path.empty()) paths.push_back(path);
    }
    if (paths.empty()) return;
    if (paths.size() == 1) return openFile(files.front());
    post([paths](Player& p) { p.open_files(paths); });
}

void Bridge::playIndex(int index)
{
    post([index](Player& p) { p.play_index(index); });
}

void Bridge::stepFile(int direction)
{
    post([direction](Player& p) { p.step_file(direction); });
}

void Bridge::selectAudioTrack(int id)
{
    post([id](Player& p) { p.select_audio_track(id); });
}

void Bridge::seekChapter(int index)
{
    post([index](Player& p) { p.seek_chapter(index); });
}

void Bridge::selectSubtitle(int id)
{
    sub_selected_ = id;
    edited(false, false, true);
    post([id](Player& p) { p.select_subtitle(id); });
}

void Bridge::loadSubtitle(const QUrl& file)
{
    const std::string path = (file.isLocalFile() ? file.toLocalFile() : file.toString()).toStdString();
    if (!path.empty()) post([path](Player& p) { p.load_subtitle(path); });
}

void Bridge::edit_subtitles(std::function<void(nitid::SubtitleStyle&)> f)
{
    // As edit_settings: the GUI's copy at once, the same edit on the player's style (keys may have changed it).
    const nitid::SubtitleStyle before = gui_.subs;
    f(gui_.subs);
    if (!(before == gui_.subs)) edited(false, false, true);
    post([f = std::move(f)](Player& p) {
        nitid::SubtitleStyle s = p.subtitle_style();
        f(s);
        p.set_subtitle_style(s);
    });
}

void Bridge::setSubtitleStyle(const QString& key, const QVariant& value)
{
    const std::string k = key.toStdString();
    const QVariant v = value;
    edit_subtitles([k, v](nitid::SubtitleStyle& s) {
        auto col = [&](uint32_t& c) {
            bool ok = false;
            const uint32_t x = v.toString().remove('#').toUInt(&ok, 16);
            if (ok) c = x;
        };
        if (k == "visible") s.visible = v.toBool();
        else if (k == "delayMs") s.delay_s = std::round(v.toDouble()) / 1000;
        else if (k == "font") s.font = v.toString().toStdString();
        else if (k == "size") s.size = std::clamp(std::round(v.toDouble()), 8.0, 200.0);
        else if (k == "bold") s.bold = v.toBool();
        else if (k == "colour") col(s.colour);
        else if (k == "outlineColour") col(s.outline_colour);
        else if (k == "outline") s.outline = std::clamp(std::round(v.toDouble() * 2) / 2, 0.0, 20.0);
        else if (k == "shadow") s.shadow = std::clamp(std::round(v.toDouble() * 2) / 2, 0.0, 20.0);
        else if (k == "shadowColour") col(s.shadow_colour);
        else if (k == "background") s.background = v.toBool();
        else if (k == "backgroundColour") col(s.background_colour);
        else if (k == "position") s.position = std::clamp(std::round(v.toDouble()), 0.0, 90.0);
        else if (k == "useBlackBars") s.use_black_bars = v.toBool();
        else if (k == "ownStyleForAss") s.own_style_for_ass = v.toBool();
        else if (k == "encoding") s.encoding = v.toString().toStdString();
        else if (k == "burnIn") s.burn_in = v.toBool();
    });
}

void Bridge::resetSubtitleLook()
{
    edit_subtitles([](nitid::SubtitleStyle& s) {
        nitid::SubtitleStyle d;
        d.visible = s.visible, d.delay_s = s.delay_s, d.encoding = s.encoding, d.burn_in = s.burn_in;
        s = d;
    });
}

void Bridge::setSubtitleLanguages(const QString& text)
{
    std::vector<std::string> langs;
    for (const QString& l : text.split(QRegularExpression("[,\\s]+"), Qt::SkipEmptyParts)) langs.push_back(l.toStdString());
    sub_langs_ = langs;
    edited(false, false, true);
    post([langs](Player& p) { p.set_subtitle_languages(langs); });
}

QStringList Bridge::subtitleFonts()
{
    if (fonts_.isEmpty())
        for (const auto& f : nitid::font_families()) fonts_ << q(f);
    return fonts_;
}

void Bridge::setLut(const QUrl& file)
{
    const std::string path = file.isEmpty() ? std::string() : (file.isLocalFile() ? file.toLocalFile() : file.toString()).toStdString();
    edit_settings([path](nitid::Settings& s) { s.adjust.lut = path; });
}

void Bridge::edit_settings(std::function<void(nitid::Settings&)> f)
{
    // The same edit on the GUI's copy (shown at once) and on the player's settings (render thread). Not a copy of the
    // whole settings: a key pressed meanwhile may have changed others there.
    nitid::Settings before = gui_.settings;
    f(gui_.settings);
    if (before != gui_.settings) edited(true, false);
    post([f = std::move(f)](Player& p) { f(p.settings()); }, true);
}

void Bridge::setSetting(const QString& key, const QVariant& value)
{
    using namespace nitid;
    const std::string k = key.toStdString();
    const int i = value.toInt();
    const float f = value.toFloat();
    const bool b = value.toBool();
    edit_settings([k, i, f, b](Settings& s) {
        if (k == "upscaler") s.upscaler = Upscaler(i);
        else if (k == "vsrQuality") s.super_res_quality = SuperResQuality(i);
        else if (k == "dlssPreset") s.dlss_preset = DlssPreset(i);
        else if (k == "sharpness") s.sharpness = f;
        else if (k == "cleanup") s.cleanup = Cleanup(i);
        else if (k == "cleanupStrength") s.cleanup_strength = SuperResQuality(i);
        else if (k == "enhance") s.enhance = Enhance(i);
        else if (k == "placement") s.dlss5_placement = Dlss5Placement(i);
        else if (k == "frameGen") s.frame_gen = FrameGen(i);
        else if (k == "fgQuality") s.frame_gen_quality = FrameGenQuality(i);
        else if (k == "dlssFgMode") s.dlss_frame_gen_mode = DlssFrameGenMode(i);
        else if (k == "multiplier") s.frame_gen_multiplier = i;
        else if (k == "sceneCuts") s.scene_cut_detection = b;
        else if (k == "compare") s.compare = b;
        else if (k == "liveMode") s.live_mode = LiveMode(i);
        else if (k == "aa") s.adjust.anti_alias = AntiAlias(i);
        else if (k == "sharpen") s.adjust.sharpen = f;
        else if (k == "brightness") s.adjust.brightness = f;
        else if (k == "contrast") s.adjust.contrast = f;
        else if (k == "saturation") s.adjust.saturation = f;
        else if (k == "gamma") s.adjust.gamma = f;
        else if (k == "temperature") s.adjust.temperature = f;
        else if (k == "lutStrength") s.adjust.lut_strength = f;
        else std::println(stderr, "nitid-qt: unknown setting {}", k);
    });
}

void Bridge::setLayer(int index, const QString& key, const QVariant& value)
{
    using namespace nitid;
    if (index < 0 || index >= kMaxDlss5Layers) return;
    const std::string k = key.toStdString();
    const float f = value.toFloat();
    const int i = value.toInt();
    const bool b = value.toBool();
    edit_settings([index, k, f, i, b](Settings& s) {
        Dlss5Layer& l = s.dlss5_layers[size_t(index)];
        if (k == "enabled") l.enabled = b;
        else if (k == "style") l.style = Dlss5Style(i);
        else if (k == "intensity") l.intensity = f;
        else if (k == "tone") l.local_tone = f;
        else if (k == "structure") l.local_structure = f;
        else if (k == "skin") l.skin = f;
        else if (k == "skinFollows") l.skin = b ? -1.0f : std::max(0.0f, l.local_structure);
        else if (k == "strength") l.strength = f;
        else if (k == "light") l.light = f;
        else if (k == "colour") l.colour = f;
    });
}

void Bridge::addLayer()
{
    edit_settings([](nitid::Settings& s) {
        int& n = s.dlss5_layer_count;
        n = std::clamp(n, 1, nitid::kMaxDlss5Layers);
        if (n < nitid::kMaxDlss5Layers) s.dlss5_layers[size_t(n++)] = nitid::Dlss5Layer{};
    });
}

void Bridge::copyLayer(int index)
{
    edit_settings([index](nitid::Settings& s) {
        int& n = s.dlss5_layer_count;
        n = std::clamp(n, 1, nitid::kMaxDlss5Layers);
        if (n < nitid::kMaxDlss5Layers && index >= 0 && index < n) s.dlss5_layers[size_t(n++)] = s.dlss5_layers[size_t(index)];
    });
}

void Bridge::removeLayer(int index)
{
    edit_settings([index](nitid::Settings& s) {
        int& n = s.dlss5_layer_count;
        n = std::clamp(n, 1, nitid::kMaxDlss5Layers);
        if (n <= 1 || index < 0 || index >= n) return;
        for (int i = index; i + 1 < nitid::kMaxDlss5Layers; ++i) s.dlss5_layers[size_t(i)] = s.dlss5_layers[size_t(i + 1)];
        s.dlss5_layers[nitid::kMaxDlss5Layers - 1] = nitid::Dlss5Layer{};
        --n;
    });
}

void Bridge::resetLayer(int index)
{
    edit_settings([index](nitid::Settings& s) {
        if (index >= 0 && index < nitid::kMaxDlss5Layers) s.dlss5_layers[size_t(index)] = nitid::Dlss5Layer{};
    });
}

void Bridge::resetPicture()
{
    edit_settings([](nitid::Settings& s) { s.adjust = nitid::Adjust{}; });
}

void Bridge::defaults()
{
    edit_settings([](nitid::Settings& s) {
        const bool compare = s.compare;
        s = nitid::Settings{};
        s.compare = compare;
    });
    emit presetMessage("default settings");
}

void Bridge::refreshPresets()
{
    QStringList l;
    for (const auto& n : nitid::list_presets()) l << q(n);
    if (l != presets_) {
        presets_ = l;
        emit presetsChanged();
    }
}

void Bridge::loadPreset(const QString& name)
{
    post([this, n = name.toStdString()](Player& p) {
        nitid::Settings t;
        std::string err;
        if (nitid::load_preset(n, t, &err)) {
            t.compare = p.settings().compare;  // a view, not part of presets
            p.settings() = t;
            p.apply_settings();
            on_gui([this, n] { emit presetMessage(q("loaded \"" + n + "\"")); });
        } else {
            on_gui([this, err] { emit presetMessage(q(err)); });
        }
    });
}

void Bridge::savePreset(const QString& name)
{
    post([this, n = name.toStdString()](Player& p) {
        std::string err;
        const bool ok = nitid::save_preset(n, p.settings(), &err);
        on_gui([this, ok, n, err] {
            refreshPresets();
            emit presetMessage(q(ok ? "saved \"" + n + "\"" : err));
        });
    });
}

void Bridge::deletePreset(const QString& name)
{
    std::string err;
    const std::string n = name.toStdString();
    const bool ok = nitid::delete_preset(n, &err);
    refreshPresets();
    emit presetMessage(q(ok ? "deleted \"" + n + "\"" : err));
}

bool Bridge::validPresetName(const QString& name) const { return nitid::valid_preset_name(name.toStdString()); }

QString Bridge::clockText(double s) const
{
    if (s < 0 || !std::isfinite(s)) s = 0;
    const int t = int(s);
    if (t >= 3600) return q(std::format("{}:{:02}:{:02}", t / 3600, t / 60 % 60, t % 60));
    return q(std::format("{}:{:02}", t / 60, t % 60));
}

QVariantList Bridge::key_list() const
{
    QVariantList l;
    for (const auto& a : nitid_app::actions())
        if (auto k = keys_.keys_text(a.action); !k.empty())
            l.append(QVariantMap{{"keys", q(k)}, {"help", QString::fromUtf8(a.help.data(), qsizetype(a.help.size()))}});
    return l;
}

QString Bridge::keys_path() const { return q(nitid_app::KeyMap::default_path()); }
QString Bridge::preset_dir() const { return q(nitid::preset_dir()); }

void Bridge::set_show_settings(bool v)
{
    if (v != show_settings_) show_settings_ = v, emit uiChanged();
}
void Bridge::set_show_subtitles(bool v)
{
    if (v != show_subtitles_) show_subtitles_ = v, emit uiChanged();
}
void Bridge::set_show_stats(bool v)
{
    if (v != show_stats_) show_stats_ = v, emit uiChanged();
}
void Bridge::set_show_playlist(bool v)
{
    if (v != show_playlist_) show_playlist_ = v, emit uiChanged();
}
void Bridge::set_show_help(bool v)
{
    if (v != show_help_) show_help_ = v, emit uiChanged();
}

} // namespace nitid_qt
