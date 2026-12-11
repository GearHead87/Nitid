#include <nitid/engine.hpp>
#include <nitid/error.hpp>

#include "audio/audio_player.hpp"
#include "core/check.hpp"
#include "core/log.hpp"
#include "core/running_average.hpp"
#include "dlss/runtime.hpp"
#include "dlss5/host.hpp"
#include "gpu/cuda_context.hpp"
#include "gpu/kernels.hpp"
#include "gpu/vulkan_context.hpp"
#include "input/ffmpeg_file_source.hpp"
#include "input/pipewire_capture.hpp"
#include "input/screencast_portal.hpp"
#include "output/recorder.hpp"
#include "output/v4l2_camera.hpp"
#include "output/swapchain_presenter.hpp"
#include "output/texture_presenter.hpp"
#include "pipeline/frame_clock.hpp"
#include "pipeline/pipeline.hpp"
#include "pipeline/render_ahead.hpp"
#include "subtitles/subtitle_renderer.hpp"
#include "vfx/vfx_api.hpp"

#include <algorithm>
#include <chrono>
#include <cmath>
#include <cstring>
#include <filesystem>
#include <optional>

namespace nitid {

using pipeline::Size;

struct Engine::Impl {
    EngineOptions options;
    Capabilities caps;
    std::unique_ptr<gpu::VulkanContext> vk;
    std::unique_ptr<gpu::CudaContext> cuda;
    std::shared_ptr<const vfx::Api> vfx;
    std::unique_ptr<gpu::Kernels> kernels;
    std::unique_ptr<dlss::Runtime> dlss;  // DLSS module (optional); started once the device exists
    std::shared_ptr<dlss5::Host> dlss5;   // DLSS 5 helper (optional), shared by the pipelines

    std::unique_ptr<output::Presenter> presenter;
    std::unique_ptr<input::FrameSource> source;
    input::PipeWireCapture* capture = nullptr;  // = source when live
    std::unique_ptr<pipeline::Pipeline> pipe;
    std::unique_ptr<audio::AudioPlayer> audio;
    OpenOptions open_options;
    SourceInfo info;
    std::vector<AudioTrack> audio_tracks;  // the open file's (0.13)
    int audio_stream = -1;                 // the one played and recorded
    std::vector<Chapter> chapters;
    float volume = 1;
    bool muted = false;
    double audio_delay = 0;

    Settings settings;
    bool paused = false;
    double speed = 1;  // playback speed (files)
    double refresh_hz = 60;
    pipeline::DisplayClock clock;
    std::unique_ptr<pipeline::RenderAhead> ahead;  // window output: the pipeline runs on its own thread
    bool waiting_first = false;                     // after open / seek: waiting for the worker's first frame
    float compare_split = 0.5f;
    double live_latency_ms = 0;
    std::optional<pipeline::Output> last_live;  // live: shown while paused or until a new frame arrives
    uint64_t last_live_gen = 0;                 // pipeline buffers it points into
    double live_start_s = 0;                    // arrival time of the first live frame
    std::optional<std::chrono::steady_clock::time_point> seek_started;  // logs how long a seek took

    Size headless_box;
    int64_t headless_n = 0;

    std::string source_path;                    // the open file ("" for live input)
    std::unique_ptr<output::Recorder> recorder;
    std::optional<RecordOptions> record_pending;  // window output: starts with the next frame shown
    double record_start = 0, record_last = -1;   // window: recording time = shown time - start
    Size record_size;
    RecordResult last_record;
    std::unique_ptr<output::V4l2Camera> camera;
    std::string camera_note;

    // Subtitles (0.11)
    static constexpr int kExternalId = 1000;          // external files' track ids start here
    std::unique_ptr<subs::Renderer> subs;              // created when a track is first shown
    std::vector<subs::Font> sub_fonts;                 // the file's attached fonts
    std::vector<SubtitleTrack> sub_tracks;             // the file's, then external ones
    std::vector<subs::ExternalSubtitles> sub_files;    // external: id = kExternalId + index
    std::shared_ptr<subs::Decoder> sub_decoder;        // the shown embedded track's (fed by the demuxer)
    std::unique_ptr<subs::Backfill> sub_backfill;      // lines around a seek target, read again
    int sub_selected = -1;
    SubtitleStyle sub_style;
    // Burn-in (recordings, camera, export): the frame copied, the subtitles drawn over it on our own stream.
    CUstream burn_stream = nullptr;
    gpu::CudaBuffer burn_frame, burn_image;
    uint64_t burn_version = UINT64_MAX;

    // The frame at ptr (size, video time t) with the subtitles on it, or ptr itself when there are none.
    CUdeviceptr burn_in(CUdeviceptr ptr, Size size, double t)
    {
        const subs::Image* img = subtitles_for(subs::Renderer::BurnIn, t, size, size);
        if (!img || !kernels->has_blend()) return ptr;
        if (!burn_stream) NITID_CU(cuStreamCreate(&burn_stream, CU_STREAM_NON_BLOCKING));
        const size_t bytes = size_t(size.w) * size.h * 4, img_bytes = size_t(img->w) * img->h * 4;
        if (burn_frame.size() != bytes) burn_frame = gpu::CudaBuffer(bytes);
        if (burn_image.size() < img_bytes) burn_image = gpu::CudaBuffer(img_bytes), burn_version = UINT64_MAX;
        NITID_CU(cuMemcpyDtoDAsync(burn_frame.ptr(), ptr, bytes, burn_stream));
        if (img->version != burn_version) {
            NITID_CU(cuMemcpyHtoDAsync(burn_image.ptr(), img->rgba.data(), img_bytes, burn_stream));
            burn_version = img->version;
        }
        kernels->blend_premul(burn_frame.ptr(), int(size.w), int(size.h), burn_image.ptr(), img->x, img->y, img->w, img->h, burn_stream);
        NITID_CU(cuStreamSynchronize(burn_stream));  // the recorder / camera read it on their own streams
        return burn_frame.ptr();
    }

    // The embedded track's lines from 15 s before t to 5 s after (the demuxer jumped past them). Headless output waits
    // for them (export: the first frames need them); a window keeps playing meanwhile.
    void backfill_subtitles(double t)
    {
        if (!sub_decoder || sub_selected < 0 || sub_selected >= kExternalId || source_path.empty()) return;
        sub_backfill = std::make_unique<subs::Backfill>(source_path, sub_selected, t - 15, t + 5, int(info.width), int(info.height));
        if (!presenter) sub_backfill->wait();
    }

    input::FfmpegFileSource* file_source()
    {
        return source && !capture ? static_cast<input::FfmpegFileSource*>(source.get()) : nullptr;
    }
    void clear_subtitles()
    {
        if (auto* f = file_source()) f->stop_subtitles();
        sub_decoder.reset();
        sub_backfill.reset();
        if (subs) subs->clear_track();
        sub_selected = -1;
        sub_tracks.clear();
        sub_files.clear();
        sub_fonts.clear();
    }
    // The subtitles for a frame of video time t (s) whose picture (`picture` pixels) is shown fitted into `frame`;
    // nullptr when there are none.
    const subs::Image* subtitles_for(subs::Renderer::View view, double t, Size frame, Size picture)
    {
        if (!subs || sub_selected < 0 || !frame.w || !picture.w) return nullptr;
        if (sub_decoder) {
            std::vector<subs::TextEvent> text;
            std::vector<subs::BitmapEvent> bitmaps;
            sub_decoder->take(text, bitmaps);
            if (sub_backfill && sub_backfill->take(text, bitmaps)) sub_backfill.reset();
            if (!text.empty() || !bitmaps.empty()) subs->add(std::move(text), std::move(bitmaps));
        }
        const pipeline::Rect r = pipeline::centre(pipeline::fit(picture, frame), frame);
        const subs::Image& img = subs->render(view, t, frame, r);
        return img.empty() ? nullptr : &img;
    }

    void camera_frame(CUdeviceptr ptr, Size size, double t)
    {
        if (!camera) return;
        try {
            camera->send(ptr, size.w, size.h, t);
        } catch (const Error& e) {
            log::error("{}", e.what());
            camera_note = e.what();
            camera.reset();
        }
    }
    static double wall_s()
    {
        return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    }

    // Window output: one shown frame (t: the video's time in seconds, or the arrival time for live input).
    void record_window_frame(CUdeviceptr ptr, Size size, double t, double nominal_fps)
    {
        if (record_pending) {
            output::RecorderConfig c;
            c.options = *record_pending;
            record_pending.reset();
            c.width = size.w;
            c.height = size.h;
            c.fps = nominal_fps;
            c.constant_rate = false;
            c.audio_file = capture ? std::string() : source_path;
            c.audio_from_s = t;
            c.audio_stream = audio_stream;
            c.preset = "p4";  // faster than export's p5: it runs on the render thread
            try {
                recorder = std::make_unique<output::Recorder>(*cuda, *kernels, c);
            } catch (const Error& e) {
                log::error("{}", e.what());
                last_record = {};
                last_record.path = c.options.path;
                last_record.ended = e.what();
                return;
            }
            record_start = t;
            record_last = -1;
            record_size = size;
            last_record = {};
            last_record.path = c.options.path;
        }
        if (!recorder) return;
        if (!(size == record_size)) {
            stop_record("the picture size changed");
            return;
        }
        const double rt = t - record_start;
        if (rt <= record_last + 1e-6) return;  // the same frame again (paused, or no new frame)
        record_last = rt;
        try {
            recorder->add(ptr, size.w, rt);
        } catch (const Error& e) {
            log::error("{}", e.what());
            stop_record(e.what());
        }
    }
    RecordResult stop_record(std::string why)
    {
        record_pending.reset();
        if (!recorder) return last_record;
        try {
            last_record = recorder->finish();
        } catch (const Error& e) {
            last_record.ended = e.what();
        }
        recorder.reset();
        if (!why.empty()) {
            last_record.ended = why;
            log::info("recording ended: {}", why);
        }
        return last_record;
    }

    RunningAverage output_ms;
    uint64_t output_frames = 0;
    double position_s = 0;
    double fps_window_start = -1;
    uint64_t fps_window_frames = 0;
    double measured_fps = 0;

    SourceInfo open_live(input::PipeWireCapture::Connect connect, Engine& self)
    {
        if (!presenter) throw Error("live input needs a window (attach_window first)");
        cuda->make_current();
        self.close_source();
        auto cap = std::make_unique<input::PipeWireCapture>(std::move(connect), *vk, *cuda, *kernels);
        capture = cap.get();
        source = std::move(cap);
        pipe = std::make_unique<pipeline::Pipeline>(*cuda, vfx, caps.super_res, caps.frame_gen, gpu_extras());
        pipe->set_live(true);
        pipe->set_source(source.get());
        info = source->info();
        info.live = true;
        info.audio = "not captured (picture only)";
        live_latency_ms = 0;
        live_start_s = 0;
        position_s = 0;
        last_live.reset();
        self.reset_stats();
        return info;
    }

    pipeline::GpuExtras gpu_extras() const
    {
        pipeline::GpuExtras g;
        g.vk = vk.get();
        g.kernels = kernels.get();
        g.dlss = dlss && dlss->started() ? dlss.get() : nullptr;
        g.dlss_note = caps.dlss_error;
        g.dlss5 = dlss5;
        return g;
    }

    // surface: the window's (it must be presentable); app_swapchain: texture output (the app makes a swapchain).
    void ensure_device(VkSurfaceKHR surface, bool app_swapchain = false)
    {
        if (vk->has_device()) return;
        vk->create_device(surface, dlss ? dlss->device_extensions() : std::vector<std::string>{}, app_swapchain);
        caps.optical_flow = vk->optical_flow;
        if (!dlss) return;
        std::string why;
        if (!dlss->start(*vk, &why)) {
            caps.dlss_error = why;
            log::warn("DLSS not available: {}", why);
            return;
        }
        caps.dlss_version = dlss->sdk_version();
        caps.dlss_dir = dlss->runtime_dir();
        caps.dlss_found_by = dlss->found_by();
        caps.dlss_super_res = dlss->caps().super_res != 0;
        caps.dlss_frame_gen = dlss->caps().frame_gen != 0;
        caps.dlss_max_multiplier = caps.dlss_frame_gen ? dlss->caps().max_generated + 1 : 0;
        if (!caps.dlss_super_res && !caps.dlss_frame_gen) caps.dlss_error = "not supported on this GPU";
    }

    // Effect availability: create (not load) each effect once.
    void probe_effects()
    {
        std::string err;
        vfx = vfx::load_api(options.vfx_runtime_dir, &err);
        if (!vfx) {
            caps.vfx_error = err;
            return;
        }
        caps.vfx_version = vfx->version;
        caps.vfx_dir = vfx->dir;
        caps.vfx_found_by = vfx->found_by;
        for (auto [name, flag] : {std::pair{"VideoSuperRes", &caps.super_res}, std::pair{"VideoFrameGeneration", &caps.frame_gen}}) {
            NvVFX_Handle h = nullptr;
            NvCV_Status st = vfx->CreateEffect(name, &h);
            if (st == NVCV_SUCCESS && h) {
                *flag = true;
                vfx->DestroyEffect(h);
            } else {
                log::warn("VFX effect {} not available ({} {})", name, int(st), vfx->ErrorString(st));
            }
        }
    }

    int effective_multiplier(bool window) const
    {
        if (!pipe) return 1;
        Stats s;
        pipe->fill_stats(s);
        if (!s.frame_gen_active) return window ? 0 : 1;  // window: 0 = no rounding needed (no generation)
        int m = settings.frame_gen_multiplier;
        if (m <= 0) return window ? 0 : 2;
        if (s.frame_gen_max_multiplier > 0) m = std::clamp(m, 2, s.frame_gen_max_multiplier);  // DLSS: whole steps
        return m;
    }

    void count_output()
    {
        ++output_frames;
        double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
        if (fps_window_start < 0) fps_window_start = now;
        ++fps_window_frames;
        if (now - fps_window_start >= 1.0) {
            measured_fps = double(fps_window_frames) / (now - fps_window_start);
            fps_window_start = now;
            fps_window_frames = 0;
        }
    }
};

Engine::Engine() : impl_(std::make_unique<Impl>()) {}
Engine::~Engine()
{
    if (!impl_) return;
    // Order matters: stop decoding, release GPU users, then the contexts.
    if (impl_->recorder || impl_->record_pending) {
        try {
            stop_recording();  // the file is finished, not left without its trailer
        } catch (const Error& e) {
            log::error("{}", e.what());
        }
    }
    if (impl_->camera) {
        impl_->cuda->make_current();
        impl_->camera.reset();
    }
    impl_->ahead.reset();  // stops the worker before the pipeline goes
    if (impl_->burn_stream) {
        impl_->cuda->make_current();
        cuStreamSynchronize(impl_->burn_stream);
        impl_->burn_frame = {};
        impl_->burn_image = {};
        cuStreamDestroy(impl_->burn_stream);
    }
    impl_->audio.reset();
    impl_->pipe.reset();
    impl_->source.reset();
    impl_->presenter.reset();
    impl_->kernels.reset();
    impl_->dlss5.reset();  // stops the helper (uses CUDA)
    impl_->dlss.reset();  // NGX shutdown needs the device
    impl_->cuda.reset();
    impl_->vk.reset();
}

std::unique_ptr<Engine> Engine::create(const EngineOptions& options)
{
    std::unique_ptr<Engine> e(new Engine());
    Impl& m = *e->impl_;
    m.options = options;
    std::string why;
    m.dlss = dlss::Runtime::load(&why);
    if (!m.dlss) {
        m.caps.dlss_error = why;
        log::info("DLSS: {}", why);
    }
    auto inst_exts = options.instance_extensions;
    if (m.dlss)
        for (auto& e : m.dlss->instance_extensions()) inst_exts.push_back(e);
    m.vk = std::make_unique<gpu::VulkanContext>(inst_exts, options.validation);
    m.cuda = std::make_unique<gpu::CudaContext>(m.vk->device_uuid);
    m.kernels = std::make_unique<gpu::Kernels>();
    m.caps.gpu_name = m.vk->props.deviceName;
    m.caps.driver_version = m.vk->driver_version();
    m.probe_effects();
    m.dlss5 = std::make_shared<dlss5::Host>(*m.cuda, options.proton);
    m.caps.dlss5 = m.dlss5->available();
    m.caps.dlss5_error = m.dlss5->note();
    if (m.caps.dlss5) {
        m.caps.dlss5_proton = m.dlss5->setup().proton.name + " (" + m.dlss5->setup().proton.version + ")";
        m.caps.dlss5_dll = m.dlss5->setup().dll;
        m.caps.dlss5_helper_dir = m.dlss5->setup().helper_dir;
    }
    for (auto& p : dlss5::find_protons()) m.caps.protons.push_back(p.name);
    // Headless use (no window to wait for): create the device now, so DLSS availability is known right away.
    if (options.instance_extensions.empty()) m.ensure_device(VK_NULL_HANDLE);
    return e;
}

const Capabilities& Engine::capabilities() const noexcept { return impl_->caps; }

SourceInfo Engine::open_file(const std::string& path, const OpenOptions& options)
{
    Impl& m = *impl_;
    m.cuda->make_current();
    m.ensure_device(VK_NULL_HANDLE);
    close_source();
    m.open_options = options;
    m.source_path = path;
    input::GpuDecode gd{m.cuda->ctx, m.kernels.get()};
    auto file = std::make_unique<input::FfmpegFileSource>(path, options, int(m.cuda->device), &gd);
    file->set_scene_cut_detection(m.settings.scene_cut_detection);
    m.sub_tracks = file->subtitle_tracks(&m.sub_fonts);
    m.audio_tracks = file->audio_tracks();
    m.chapters = file->chapters();
    m.audio_stream = file->default_audio_track();
    if (options.audio_track >= 0) {
        if (std::none_of(m.audio_tracks.begin(), m.audio_tracks.end(), [&](const AudioTrack& t) { return t.id == options.audio_track; }))
            failf("{} has no sound track {}", std::filesystem::path(path).filename().string(), options.audio_track);
        m.audio_stream = options.audio_track;
    }
    if (m.subs) m.subs->add_fonts(m.sub_fonts);
    m.source = std::move(file);
    m.pipe = std::make_unique<pipeline::Pipeline>(*m.cuda, m.vfx, m.caps.super_res, m.caps.frame_gen, m.gpu_extras());
    m.pipe->set_source(m.source.get());
    m.clock.reset();
    m.headless_n = 0;
    m.info = m.source->info();
    if (!m.presenter) {
        m.info.audio = "not played (no window)";
    } else if (!options.audio) {
        m.info.audio = "off";
    } else {
        std::string note;
        m.audio = m.audio_stream >= 0 ? audio::AudioPlayer::open(path, m.audio_stream, &note) : nullptr;
        if (m.audio_stream < 0) note = "no audio in this file";
        if (m.audio) {
            m.audio->set_volume(m.volume);
            m.audio->set_muted(m.muted);
            m.audio->set_delay(m.audio_delay);
            m.audio->set_paused(m.paused);
            m.audio->set_speed(m.speed, 0);
            m.info.audio = m.audio->stats().description;
            m.info.has_audio = true;
        } else {
            m.info.audio = note;
            log::info("No sound: {}", note);
        }
    }
    if (m.presenter) {
        m.ahead = std::make_unique<pipeline::RenderAhead>(*m.cuda, *m.pipe);
        m.ahead->configure(m.presenter->window_size(), m.settings);
        m.ahead->start(0, m.info.fps / m.refresh_hz * m.speed);
        m.waiting_first = true;
    }
    reset_stats();
    return m.info;
}

SourceInfo Engine::open_pipewire(const std::string& target)
{
    return impl_->open_live([target](input::PipeWireCapture::Target& t, std::string&, const std::atomic<bool>&,
                                     const std::function<void(std::string)>&) {
        // A number is a node id; anything else a node name or serial.
        if (!target.empty() && target.find_first_not_of("0123456789") == std::string::npos) t.node = uint32_t(std::stoul(target));
        else t.target = target;
        t.name = "PipeWire " + target;
        return true;
    }, *this);
}

SourceInfo Engine::open_screen_capture(const ScreenCaptureOptions& options)
{
    return impl_->open_live([options](input::PipeWireCapture::Target& t, std::string& error, const std::atomic<bool>& stop,
                                      const std::function<void(std::string)>& status) {
        auto portal = std::make_shared<input::ScreenCastPortal>();
        input::ScreenCastPortal::Options o{options.monitors, options.windows, options.cursor, options.remember};
        std::string token = options.remember ? input::ScreenCastPortal::load_token() : std::string();
        if (!options.remember) input::ScreenCastPortal::forget_token();  // a token from an older Nitid would skip the dialog
        status("asking the desktop for permission");
        if (!portal->start(o, token, t.fd, t.node, error, stop, status)) return false;
        if (options.remember && !token.empty()) input::ScreenCastPortal::save_token(token);
        t.name = "Screen capture";
        t.keep_alive = portal;
        return true;
    }, *this);
}

void Engine::close_source()
{
    Impl& m = *impl_;
    if (m.recorder || m.record_pending) stop_recording();
    m.clear_subtitles();
    m.source_path.clear();
    m.audio_tracks.clear();
    m.chapters.clear();
    m.audio_stream = -1;
    m.capture = nullptr;
    m.ahead.reset();
    m.audio.reset();
    m.pipe.reset();
    m.source.reset();
}

bool Engine::has_source() const noexcept { return impl_->source != nullptr; }

void Engine::set_settings(const Settings& s)
{
    impl_->settings = s;
    if (impl_->source && !impl_->capture)
        static_cast<input::FfmpegFileSource*>(impl_->source.get())->set_scene_cut_detection(s.scene_cut_detection);
}

const Settings& Engine::settings() const noexcept { return impl_->settings; }

Stats Engine::stats() const
{
    const Impl& m = *impl_;
    Stats s;
    if (m.ahead) m.ahead->fill_stats(s);
    else if (m.pipe) m.pipe->fill_stats(s);
    if (m.source) s.source_fps = m.source->info().fps;
    s.camera_active = m.camera != nullptr;
    s.camera_device = m.camera ? m.camera->device() : std::string();
    s.camera_frames = m.camera ? m.camera->frames() : 0;
    s.camera_note = m.camera_note;
    if (m.recorder || m.record_pending) {
        s.recording = true;
        s.record_s = std::max(0.0, m.record_last);
        s.record_frames = m.recorder ? m.recorder->frames() : 0;
        s.record_path = m.recorder ? m.last_record.path : m.record_pending->path;
    }
    if (m.capture) {
        s.live = true;
        s.capture_status = m.capture->status();
        s.capture_failed = m.capture->failed();
        s.capture_fps = m.pipe && m.pipe->live_interval() > 0 ? 1.0 / m.pipe->live_interval() : 0;
        s.source_fps = s.capture_fps;
        s.live_latency_ms = m.live_latency_ms;
        s.capture_dropped = m.capture->dropped();
    }
    s.display_hz = m.presenter ? m.refresh_hz : 0;
    s.output_frames = m.output_frames;
    s.output_fps = m.presenter ? m.presenter->measured_fps() : m.measured_fps;
    s.missed_refreshes = m.presenter ? m.presenter->missed_refreshes() : 0;
    if (m.presenter) {
        s.output_width = m.presenter->window_size().w;
        s.output_height = m.presenter->window_size().h;
    } else {
        s.output_width = s.work_width;
        s.output_height = s.work_height;
    }
    s.position_s = m.position_s;
    s.speed = m.capture ? 1.0 : m.speed;
    s.avg.output_ms = m.output_ms.value();
    if (m.presenter) {
        s.display_latency_ms = m.presenter->display_latency_s() * 1000;
        auto r = m.presenter->video_rect();
        s.video_x = r.x, s.video_y = r.y, s.video_w = r.w, s.video_h = r.h;
    }
    if (m.audio) {
        auto a = m.audio->stats();
        s.audio_active = true;
        s.av_sync_ms = a.sync_error_ms;
        s.av_sync_max_ms = a.max_sync_error_ms;
        s.audio_speed = a.speed;
        s.audio_latency_ms = a.latency_ms;
        s.audio_resyncs = a.resyncs;
        s.audio_underruns = a.underruns;
    }
    return s;
}

void Engine::reset_stats()
{
    Impl& m = *impl_;
    if (m.ahead) m.ahead->reset_stats();  // the worker resets the pipeline's counters
    else if (m.pipe) m.pipe->reset_stats();
    if (m.presenter) m.presenter->reset_stats();
    m.output_ms.reset();
    m.output_frames = 0;
    if (m.audio) m.audio->reset_stats();
}

void Engine::set_paused(bool p)
{
    impl_->paused = p;
    if (impl_->audio) impl_->audio->set_paused(p);
}

void Engine::set_volume(float g)
{
    impl_->volume = std::max(0.0f, g);
    if (impl_->audio) impl_->audio->set_volume(impl_->volume);
}

void Engine::set_muted(bool mu)
{
    impl_->muted = mu;
    if (impl_->audio) impl_->audio->set_muted(mu);
}

void Engine::set_audio_delay(double s)
{
    impl_->audio_delay = s;
    if (impl_->audio) impl_->audio->set_delay(s);
}

void Engine::set_compare_split(float split) { impl_->compare_split = std::clamp(split, 0.0f, 1.0f); }
float Engine::compare_split() const noexcept { return impl_->compare_split; }

float Engine::volume() const noexcept { return impl_->volume; }
bool Engine::muted() const noexcept { return impl_->muted; }
double Engine::audio_delay() const noexcept { return impl_->audio_delay; }
bool Engine::paused() const noexcept { return impl_->paused; }

void Engine::set_speed(double speed)
{
    Impl& m = *impl_;
    speed = std::clamp(speed, 0.25, 4.0);
    if (speed == m.speed) return;
    m.speed = speed;
    if (m.audio) m.audio->set_speed(speed, m.position_s);
}

double Engine::speed() const noexcept { return impl_->speed; }

void Engine::seek(double seconds)
{
    Impl& m = *impl_;
    if (!m.source || m.capture) return;  // live input can't seek
    const auto& info = m.source->info();
    double last = info.duration_s > 0 ? std::max(0.0, info.duration_s - 1.0 / info.fps) : seconds;
    seconds = std::clamp(seconds, 0.0, last);
    m.cuda->make_current();
    if (m.presenter && (m.recorder || m.record_pending)) m.stop_record("seeking ends a recording");
    m.seek_started = std::chrono::steady_clock::now();
    if (m.ahead) m.ahead->stop();  // the worker must not be inside the pipeline while it restarts
    m.source->seek(seconds);
    if (m.audio) m.audio->seek(seconds);
    m.pipe->restart();
    m.clock.seek(seconds);
    if (m.ahead) {
        m.ahead->start(seconds * info.fps, info.fps / m.refresh_hz * m.speed);
        m.waiting_first = true;
    }
    m.position_s = seconds;
    m.headless_n = int64_t(std::llround(seconds * info.fps * std::max(1, m.effective_multiplier(false))));
    m.backfill_subtitles(seconds);
}

double Engine::position() const noexcept { return impl_->position_s; }

SourceInfo Engine::source_info() const { return impl_->source ? impl_->info : SourceInfo{}; }

// --- Sound tracks and chapters (0.13) ---------------------------------------------------------------------------------

std::vector<AudioTrack> Engine::audio_tracks() const { return impl_->audio_tracks; }
int Engine::audio_track() const noexcept { return impl_->audio_stream; }
std::vector<Chapter> Engine::chapters() const { return impl_->chapters; }

void Engine::select_audio_track(int id)
{
    Impl& m = *impl_;
    if (!m.file_source()) throw Error("sound tracks need a video file (not live input)");
    if (std::none_of(m.audio_tracks.begin(), m.audio_tracks.end(), [&](const AudioTrack& t) { return t.id == id; }))
        failf("the file has no sound track {}", id);
    if (id == m.audio_stream) return;
    // Window output with sound on: a new player for that track, at the picture's position. (Headless output only
    // remembers it: an export copies that track.)
    if (m.presenter && m.open_options.audio) {
        std::string note;
        auto a = audio::AudioPlayer::open(m.source_path, id, &note);
        if (!a) failf("can't play that sound track: {}", note);
        a->set_volume(m.volume);
        a->set_muted(m.muted);
        a->set_delay(m.audio_delay);
        a->set_paused(m.paused);
        a->set_speed(m.speed, m.position_s);
        a->seek(m.position_s);
        m.audio = std::move(a);
        m.info.audio = m.audio->stats().description;
        m.info.has_audio = true;
    }
    m.audio_stream = id;
    m.open_options.audio_track = id;
    log::info("Sound track {}", id);
}

std::vector<SubtitleTrack> Engine::subtitle_tracks() const { return impl_->sub_tracks; }

int Engine::load_subtitle_file(const std::string& path)
{
    Impl& m = *impl_;
    if (!m.file_source()) throw Error("subtitles need a video file (not live input)");
    const auto& info = m.source->info();
    auto x = subs::load_external(path, m.sub_style.encoding, int(info.width), int(info.height));
    // The same file again (another encoding): replaces it, and shows the new text if it was shown.
    for (size_t i = 0; i < m.sub_files.size(); ++i) {
        if (m.sub_files[i].track.path != path) continue;
        x.track.id = Impl::kExternalId + int(i);
        for (auto& t : m.sub_tracks)
            if (t.id == x.track.id) t = x.track;
        m.sub_files[i] = std::move(x);
        if (m.sub_selected == Impl::kExternalId + int(i)) select_subtitle(m.sub_selected);
        return Impl::kExternalId + int(i);
    }
    x.track.id = Impl::kExternalId + int(m.sub_files.size());
    m.sub_tracks.push_back(x.track);
    m.sub_files.push_back(std::move(x));
    return m.sub_tracks.back().id;
}

void Engine::select_subtitle(int id)
{
    Impl& m = *impl_;
    auto* file = m.file_source();
    if (file) file->stop_subtitles();
    m.sub_decoder.reset();
    if (m.subs) m.subs->clear_track();
    m.sub_selected = -1;
    if (id < 0 || !file) return;
    if (!m.subs) {
        m.subs = std::make_unique<subs::Renderer>();
        m.subs->add_fonts(m.sub_fonts);
    }
    m.subs->set_style(m.sub_style);
    const auto& info = m.source->info();
    if (id >= Impl::kExternalId) {
        const size_t i = size_t(id - Impl::kExternalId);
        if (i >= m.sub_files.size()) throw Error(std::format("no subtitle track {}", id));
        const auto& x = m.sub_files[i];
        m.subs->set_track(x.format, int(info.width), int(info.height));
        m.subs->add(x.text, x.bitmaps);
        m.sub_selected = id;
        return;
    }
    auto d = file->start_subtitles(id);
    if (!d) throw Error(std::format("no subtitle track {}", id));
    m.sub_decoder = d;
    m.subs->set_track(d->format(), int(info.width), int(info.height));
    m.sub_selected = id;
    m.backfill_subtitles(m.position_s);  // the demuxer has read past the lines around now
}

int Engine::subtitle() const noexcept { return impl_->sub_selected; }

void Engine::set_subtitle_style(const SubtitleStyle& style)
{
    impl_->sub_style = style;
    if (impl_->subs) impl_->subs->set_style(style);
}

const SubtitleStyle& Engine::subtitle_style() const noexcept { return impl_->sub_style; }

void Engine::attach_window(const WindowTarget& target)
{
    Impl& m = *impl_;
    if (m.vk->has_device() && !m.vk->swapchain)
        throw Error("attach_window() must be called before open_file()");
    VkSurfaceKHR surface = target.create_surface ? target.create_surface(m.vk->instance) : VK_NULL_HANDLE;
    if (!surface) throw Error("The app could not create a Vulkan surface for its window");
    m.ensure_device(surface);
    m.presenter = std::make_unique<output::SwapchainPresenter>(*m.vk, *m.cuda, surface, Size{target.width, target.height});
    set_refresh_rate(target.refresh_hz);
}

void Engine::attach_texture_output(const TextureTarget& target)
{
    Impl& m = *impl_;
    if (m.vk->has_device() && !m.vk->swapchain)
        throw Error("attach_texture_output() must be called before open_file()");
    m.ensure_device(VK_NULL_HANDLE, true);
    m.presenter = std::make_unique<output::TexturePresenter>(*m.vk, *m.cuda, Size{target.width, target.height},
                                                             target.display_latency_s);
    set_refresh_rate(target.refresh_hz);
}

TextureImage Engine::texture_image() const
{
    TextureImage t;
    if (auto* tp = dynamic_cast<output::TexturePresenter*>(impl_->presenter.get())) {
        t.image = tp->image();
        t.width = std::max(1u, tp->window_size().w);
        t.height = std::max(1u, tp->window_size().h);
    }
    return t;
}

bool Engine::render_texture_frame(VkCommandBuffer cmd)
{
    auto* tp = dynamic_cast<output::TexturePresenter*>(impl_->presenter.get());
    if (!tp) throw Error("render_texture_frame() needs attach_texture_output() first");
    tp->begin(cmd);
    struct End {
        output::TexturePresenter* tp;
        ~End() { tp->end(); }
    } end{tp};
    return render_frame();
}

void Engine::resize_window(std::uint32_t width, std::uint32_t height)
{
    if (impl_->presenter) impl_->presenter->resize({width, height});
}

void Engine::set_refresh_rate(double hz)
{
    impl_->refresh_hz = hz > 1 ? hz : 60;
    if (impl_->presenter) impl_->presenter->set_refresh_period(1.0 / impl_->refresh_hz);
}

bool Engine::render_frame()
{
    Impl& m = *impl_;
    if (!m.presenter) throw Error("render_frame() needs attach_window() first");
    m.cuda->make_current();
    m.presenter->set_subtitles(nullptr);
    if (!m.source) {
        m.presenter->present(0, {});
        return true;
    }
    if (m.capture) return render_live();
    const double fps = m.source->info().fps;
    const double period = 1.0 / m.refresh_hz;
    const double step = fps * period * m.speed;  // source frames per refresh
    m.ahead->configure(m.presenter->window_size(), m.settings);

    // After open / seek: keep showing the old picture until the worker has the first new frame, then start the
    // clock from that frame (so neither the picture nor the sound jumps ahead by the decoding time).
    if (m.waiting_first) {
        auto f = m.ahead->wait_first(m.ahead->shown() ? 4 : 30);
        if (!f) {
            auto old = m.ahead->shown();
            m.output_ms.add(m.presenter->present(old ? old->ptr : 0, old ? old->size : pipeline::Size{}));
            if (m.ahead->finished()) return end_of_source();
            return true;
        }
        m.waiting_first = false;
        m.clock.seek(f->pos / fps);
        if (m.seek_started) {
            log::info("seek to {:.3f} s: first frame ready after {:.0f} ms", f->pos / fps, ms_since(*m.seek_started));
            m.seek_started.reset();
        }
    }

    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const double pos = m.clock.tick(now, period, m.paused, m.speed) * fps;
    auto f = m.ahead->take(pos, step, period);
    if (!f) {
        m.presenter->present(0, {});
        return true;
    }
    if (m.ahead->finished() && pos >= f->pos + 1.0) return end_of_source();

    m.position_s = f->pos / fps;
    if (m.audio) {
        // What is on screen about display_latency after present() is the display clock's time; the sound follows
        // the clock (smooth), not the frame grid (with a frame-gen stride the frame is up to stride-1 refreshes
        // older than the clock).
        auto when = std::chrono::steady_clock::now() + std::chrono::duration<double>(m.presenter->display_latency_s());
        m.audio->sync(pos / fps, std::chrono::duration_cast<std::chrono::nanoseconds>(when.time_since_epoch()).count());
    }
    m.presenter->set_subtitles(m.subtitles_for(subs::Renderer::Window, f->pos / fps, m.presenter->window_size(), f->size));
    m.output_ms.add(m.settings.compare ? m.presenter->present(f->ptr, f->size, f->orig, f->orig_size, m.compare_split)
                                       : m.presenter->present(f->ptr, f->size));
    m.presenter->set_subtitles(nullptr);
    if (m.recorder || m.record_pending) {
        // (the nominal rate is only a hint for the file's header: frames carry their own times)
        const double nominal = m.settings.frame_gen == FrameGen::Off  ? fps
                               : m.settings.frame_gen_multiplier > 0 ? fps * m.settings.frame_gen_multiplier
                                                                      : m.refresh_hz;
        m.record_window_frame(m.sub_style.burn_in ? m.burn_in(f->ptr, f->size, f->pos / fps) : f->ptr, f->size, f->pos / fps, nominal);
    }
    if (m.camera) m.camera_frame(m.sub_style.burn_in ? m.burn_in(f->ptr, f->size, f->pos / fps) : f->ptr, f->size, Impl::wall_s());
    m.count_output();
    return true;
}

bool Engine::render_live()
{
    Impl& m = *impl_;
    m.pipe->configure(m.presenter->window_size(), m.settings);
    const double now = std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
    const bool smooth = m.settings.live_mode == LiveMode::Smooth;
    // Smooth: show the moment one frame interval (+ one refresh of margin) ago, so there is a frame after it.
    const double target = now - (m.pipe->live_interval() + 1.0 / m.refresh_hz);
    if (m.last_live && m.pipe->generation() != m.last_live_gen) m.last_live.reset();  // buffers reallocated
    std::optional<pipeline::Output> out;
    if (!m.paused || !m.last_live) out = m.pipe->produce_live(smooth, target);
    if (out) {
        m.last_live = out;
        m.last_live_gen = m.pipe->generation();
    } else {
        out = m.last_live;
    }
    if (!out) {
        m.presenter->present(0, {});  // waiting for the first frame (or the permission dialog)
        return true;
    }
    if (m.live_start_s <= 0) m.live_start_s = out->arrival_s;
    m.position_s = out->arrival_s - m.live_start_s;  // seconds since the first frame (for the app's clock / tests)
    const double lat = (now - out->arrival_s) * 1000 + m.presenter->display_latency_s() * 1000;
    if (!m.paused) m.live_latency_ms = m.live_latency_ms > 0 ? m.live_latency_ms + (lat - m.live_latency_ms) * 0.05 : lat;
    m.output_ms.add(m.settings.compare ? m.presenter->present(out->ptr, out->size, out->orig, out->orig_size, m.compare_split)
                                       : m.presenter->present(out->ptr, out->size));
    if (m.recorder || m.record_pending) m.record_window_frame(out->ptr, out->size, out->arrival_s, m.refresh_hz);
    if (m.camera) m.camera_frame(out->ptr, out->size, Impl::wall_s());
    m.count_output();
    return true;
}

bool Engine::end_of_source()
{
    Impl& m = *impl_;
    if (m.open_options.loop) {
        seek(0);
        return render_frame();
    }
    // Keep showing the last frame (and the app's overlay) until the app seeks or closes.
    auto last = m.ahead->shown();
    if (last)
        m.presenter->set_subtitles(m.subtitles_for(subs::Renderer::Window, last->pos / m.source->info().fps,
                                                   m.presenter->window_size(), last->size));
    m.presenter->present(last ? last->ptr : 0, last ? last->size : pipeline::Size{});
    m.presenter->set_subtitles(nullptr);
    if (m.camera && last)
        m.camera_frame(m.sub_style.burn_in ? m.burn_in(last->ptr, last->size, last->pos / m.source->info().fps) : last->ptr,
                       last->size, Impl::wall_s());
    return false;
}

void Engine::set_overlay(OverlayCallback overlay)
{
    if (impl_->presenter) impl_->presenter->set_overlay(std::move(overlay));
}

VulkanDevice Engine::vulkan_device() const
{
    const Impl& m = *impl_;
    VulkanDevice d;
    d.api_version = VK_API_VERSION_1_3;
    d.instance = m.vk->instance;
    d.physical_device = m.vk->phys;
    d.device = m.vk->device;
    d.queue_family = m.vk->queue_family;
    d.queue_index = 0;
    d.queue = m.vk->queue;
    if (m.presenter) {
        d.window_format = m.presenter->format();
        d.window_image_count = m.presenter->image_count();
    }
    return d;
}

void Engine::capture_next_window_frame(const std::string& ppm_path)
{
    if (impl_->presenter) impl_->presenter->capture_next(ppm_path);
}

bool Engine::wait_for_effects(double timeout_s)
{
    Impl& m = *impl_;
    if (!m.pipe) return true;
    m.cuda->make_current();
    if (m.headless_box.w) m.pipe->configure(m.headless_box, m.settings);
    return m.pipe->wait_for_enhance(timeout_s);
}

void Engine::set_headless_output(std::uint32_t width, std::uint32_t height)
{
    Impl& m = *impl_;
    if (!m.source) throw Error("set_headless_output() needs an open source");
    m.headless_box = width && height ? Size{width, height} : Size{m.source->info().width, m.source->info().height};
    m.cuda->make_current();
    m.pipe->configure(m.headless_box, m.settings);
}

std::uint32_t Engine::headless_width() const noexcept { return impl_->pipe ? impl_->pipe->work_size().w : 0; }
std::uint32_t Engine::headless_height() const noexcept { return impl_->pipe ? impl_->pipe->work_size().h : 0; }

double Engine::headless_fps() const noexcept
{
    const Impl& m = *impl_;
    return m.source ? m.source->info().fps * m.effective_multiplier(false) : 0;
}

bool Engine::render_headless(std::span<std::uint8_t> rgba)
{
    Impl& m = *impl_;
    if (!m.source) throw Error("render_headless() needs an open source");
    m.cuda->make_current();
    if (!m.headless_box.w) set_headless_output(0, 0);
    m.pipe->configure(m.headless_box, m.settings);
    int mult = m.effective_multiplier(false);
    double position = double(m.headless_n) / mult;
    auto out = m.pipe->produce(position, mult);
    if (!out) return false;
    ++m.headless_n;
    m.position_s = position / m.source->info().fps;
    if (m.recorder || m.camera || m.sub_selected >= 0) m.cuda->sync();  // (they convert on their own streams)
    // Export: the subtitle track chosen is always burnt in (there is no window to draw it over).
    const CUdeviceptr frame = m.sub_selected >= 0 ? m.burn_in(out->ptr, out->size, position / m.source->info().fps) : out->ptr;
    if (m.recorder) m.recorder->add(frame, out->size.w, 0);
    if (m.camera) m.camera_frame(frame, out->size, position / m.source->info().fps);
    if (!rgba.empty()) {
        size_t bytes = size_t(out->size.w) * out->size.h * 4;
        if (rgba.size() < bytes) throw Error("render_headless(): output buffer too small");
        auto t0 = SteadyClock::now();
        NITID_CU(cuMemcpyDtoHAsync(rgba.data(), frame, bytes, m.cuda->stream));
        m.cuda->sync();
        m.output_ms.add(ms_since(t0));
    }
    m.count_output();
    return true;
}

void Engine::start_recording(const RecordOptions& options)
{
    Impl& m = *impl_;
    if (!m.source) throw Error("start_recording() needs an open source");
    if (m.recorder || m.record_pending) throw Error("already recording");
    m.cuda->make_current();
    if (m.presenter) {
        m.record_pending = options;  // opened with the next frame shown (its size)
        return;
    }
    if (!m.headless_box.w) set_headless_output(0, 0);
    m.pipe->configure(m.headless_box, m.settings);
    output::RecorderConfig c;
    c.options = options;
    c.width = m.pipe->work_size().w;
    c.height = m.pipe->work_size().h;
    c.fps = headless_fps();
    c.constant_rate = true;
    c.audio_file = m.source_path;
    c.audio_stream = m.audio_stream;
    const int mult = m.effective_multiplier(false);
    c.audio_from_s = double(m.headless_n) / mult / m.source->info().fps;
    m.recorder = std::make_unique<output::Recorder>(*m.cuda, *m.kernels, c);
}

RecordResult Engine::stop_recording()
{
    Impl& m = *impl_;
    if (!m.recorder && !m.record_pending) return {};
    m.cuda->make_current();
    return m.stop_record("");
}

void Engine::start_camera(const CameraOptions& options)
{
    Impl& m = *impl_;
    if (!m.cuda || !m.kernels) throw Error("start_camera() needs the GPU device (open a source or attach a window first)");
    m.cuda->make_current();
    m.camera.reset();
    m.camera_note.clear();
    m.camera = std::make_unique<output::V4l2Camera>(*m.cuda, *m.kernels, options.device, options.width, options.height, options.max_fps);
}

void Engine::stop_camera()
{
    Impl& m = *impl_;
    m.cuda->make_current();
    m.camera.reset();
}

bool Engine::camera_active() const noexcept { return impl_->camera != nullptr; }

bool Engine::recording() const noexcept { return impl_->recorder != nullptr || impl_->record_pending.has_value(); }

RecordResult Engine::last_recording() const { return impl_->last_record; }

std::string_view to_string(VideoCodec c) noexcept
{
    switch (c) {
        case VideoCodec::H264: return "h264";
        case VideoCodec::Hevc: return "hevc";
        case VideoCodec::Av1: return "av1";
    }
    return "?";
}

bool parse_video_codec(std::string_view name, VideoCodec& c) noexcept
{
    for (auto v : {VideoCodec::H264, VideoCodec::Hevc, VideoCodec::Av1})
        if (name == to_string(v)) return c = v, true;
    if (name == "h265") return c = VideoCodec::Hevc, true;
    return false;
}

} // namespace nitid
