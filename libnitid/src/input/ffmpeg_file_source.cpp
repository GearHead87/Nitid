#include "input/ffmpeg_file_source.hpp"

#include "core/check.hpp"
#include "core/log.hpp"
#include "core/running_average.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_cuda.h>
#include <libavutil/imgutils.h>
#include <libavutil/opt.h>
#include <libavutil/pixdesc.h>
#include <libswscale/swscale.h>
}

#include <algorithm>
#include <filesystem>

namespace nitid::input {

namespace {

std::string av_err(int e)
{
    char buf[AV_ERROR_MAX_STRING_SIZE]{};
    av_strerror(e, buf, sizeof buf);
    return buf;
}

bool supports_cuda(const AVCodec* c)
{
    for (int i = 0;; ++i) {
        const AVCodecHWConfig* cfg = avcodec_get_hw_config(c, i);
        if (!cfg) return false;
        if (cfg->device_type == AV_HWDEVICE_TYPE_CUDA && (cfg->methods & AV_CODEC_HW_CONFIG_METHOD_HW_DEVICE_CTX)) return true;
    }
}

// The default decoder for a codec may not support NVDEC (e.g. libdav1d for AV1). Prefer one that does.
const AVCodec* nvdec_capable_decoder(const AVCodec* preferred)
{
    if (supports_cuda(preferred)) return preferred;
    void* it = nullptr;
    while (const AVCodec* c = av_codec_iterate(&it))
        if (av_codec_is_decoder(c) && c->id == preferred->id && supports_cuda(c)) return c;
    return nullptr;
}

AVPixelFormat pick_cuda_format(AVCodecContext*, const AVPixelFormat* fmts)
{
    for (const AVPixelFormat* p = fmts; *p != AV_PIX_FMT_NONE; ++p)
        if (*p == AV_PIX_FMT_CUDA) return *p;
    return fmts[0];  // decoder can't use NVDEC for this stream: software
}

int sws_colorspace(AVColorSpace cs)
{
    switch (cs) {
        case AVCOL_SPC_BT709: return SWS_CS_ITU709;
        case AVCOL_SPC_BT2020_NCL:
        case AVCOL_SPC_BT2020_CL: return SWS_CS_BT2020;
        case AVCOL_SPC_SMPTE170M:
        case AVCOL_SPC_BT470BG: return SWS_CS_ITU601;
        default: return -1;  // unspecified: guess from size below
    }
}

} // namespace

struct FfmpegFileSource::Ffmpeg {
    AVFormatContext* fmt = nullptr;
    AVCodecContext* dec = nullptr;
    AVBufferRef* hw = nullptr;
    SwsContext* sws = nullptr;
    int stream = -1;
    AVPixelFormat sws_fmt = AV_PIX_FMT_NONE;
    int sws_w = 0, sws_h = 0;
    AVPacket* pkt = nullptr;
    AVFrame* frame = nullptr;
    AVFrame* sw = nullptr;
    int64_t decoded = 0;  // file frame number of the next decoder output (before source_step)
    // After a seek: the decoder restarts at a keyframe before the target. The first frame's timestamp sets
    // `decoded`; frames before `first_wanted` (a file frame number) are dropped before colour conversion.
    bool resync = false;
    int64_t first_wanted = 0;
    double native_fps = 30;

    ~Ffmpeg()
    {
        sws_freeContext(sws);
        av_frame_free(&frame);
        av_frame_free(&sw);
        av_packet_free(&pkt);
        avcodec_free_context(&dec);
        av_buffer_unref(&hw);
        avformat_close_input(&fmt);
    }
};

FfmpegFileSource::FfmpegFileSource(const std::string& path, const OpenOptions& options, int cuda_device,
                                   const GpuDecode* gpu)
    : ff_(std::make_unique<Ffmpeg>()), opts_(options)
{
    if (gpu && gpu->ctx && gpu->kernels && gpu->kernels->available()) {
        ctx_ = gpu->ctx;
        kernels_ = gpu->kernels;
        // Non-blocking: ordered only with FFmpeg's copies (which use this stream too) and our kernels,
        // never waits for the render thread's VFX work.
        NITID_CU(cuStreamCreate(&stream_, CU_STREAM_NON_BLOCKING));
    }
    opts_.source_step = std::max(1, opts_.source_step);
    Ffmpeg& f = *ff_;
    int e = avformat_open_input(&f.fmt, path.c_str(), nullptr, nullptr);
    if (e < 0) failf("Can't open {}: {}", path, av_err(e));
    if ((e = avformat_find_stream_info(f.fmt, nullptr)) < 0) failf("Can't read {}: {}", path, av_err(e));
    const AVCodec* codec = nullptr;
    f.stream = av_find_best_stream(f.fmt, AVMEDIA_TYPE_VIDEO, -1, -1, &codec, 0);
    if (f.stream < 0 || !codec) failf("No playable video stream in {}", path);
    AVStream* st = f.fmt->streams[f.stream];
    const AVCodec* hw_codec = opts_.hw_decode ? nvdec_capable_decoder(codec) : nullptr;
    if (hw_codec) codec = hw_codec;

    f.dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(f.dec, st->codecpar);
    f.dec->pkt_timebase = st->time_base;
    std::string decoder = "software";
    if (hw_codec) {
        int ok = -1;
        if (ctx_) {
            // Decode into Nitid's CUDA context on our stream, so frames can be used without copies.
            f.hw = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_CUDA);
            auto* cc = static_cast<AVCUDADeviceContext*>(reinterpret_cast<AVHWDeviceContext*>(f.hw->data)->hwctx);
            cc->cuda_ctx = ctx_;
            cc->stream = stream_;
            ok = av_hwdevice_ctx_init(f.hw);
            if (ok < 0) av_buffer_unref(&f.hw);
        }
        if (ok < 0) {
            std::string dev = std::to_string(cuda_device);
            ok = av_hwdevice_ctx_create(&f.hw, AV_HWDEVICE_TYPE_CUDA, dev.c_str(), nullptr, 0);
            ctx_ = nullptr;  // FFmpeg's own context: CPU colour conversion
        }
        if (ok == 0) {
            f.dec->hw_device_ctx = av_buffer_ref(f.hw);
            f.dec->get_format = pick_cuda_format;
            decoder = ctx_ ? "NVDEC + GPU colour conversion" : "NVDEC (cuda)";
        } else {
            log::warn("NVDEC not available, decoding in software");
        }
    } else if (opts_.hw_decode) {
        log::info("{} has no NVDEC decoder in this FFmpeg build; decoding in software", codec->name);
    }
    if (decoder == "software") decoder = std::string("software (") + codec->name + ")";
    f.dec->thread_count = 0;  // auto (software decoding; ignored by NVDEC)
    if ((e = avcodec_open2(f.dec, codec, nullptr)) < 0) failf("Can't open the {} decoder: {}", codec->name, av_err(e));
    f.pkt = av_packet_alloc();
    f.frame = av_frame_alloc();
    f.sw = av_frame_alloc();

    AVRational fr = st->avg_frame_rate.num ? st->avg_frame_rate : st->r_frame_rate;
    double fps = fr.num && fr.den ? av_q2d(fr) : 30.0;
    f.native_fps = fps;
    info_.name = std::filesystem::path(path).filename().string();
    info_.codec = codec->name;
    info_.decoder = decoder;
    info_.width = uint32_t(st->codecpar->width);
    info_.height = uint32_t(st->codecpar->height);
    info_.fps = fps / opts_.source_step;
    info_.duration_s = f.fmt->duration > 0 ? double(f.fmt->duration) / AV_TIME_BASE : 0;
    log::info("Opened {}: {} {}x{} @ {:.3f} fps, {:.1f} s, decoder {}{}", info_.name, info_.codec, info_.width,
              info_.height, fps, info_.duration_s, decoder,
              opts_.source_step > 1 ? std::format(", using every {} frames", opts_.source_step) : "");
    start_thread();
}

std::vector<SubtitleTrack> FfmpegFileSource::subtitle_tracks(std::vector<subs::Font>* fonts) const
{
    return subs::list_tracks(ff_->fmt, fonts);
}

std::vector<AudioTrack> FfmpegFileSource::audio_tracks() const
{
    auto meta = [](AVDictionary* d, const char* key) {
        const AVDictionaryEntry* e = av_dict_get(d, key, nullptr, 0);
        return std::string(e && e->value ? e->value : "");
    };
    std::vector<AudioTrack> tracks;
    for (unsigned i = 0; i < ff_->fmt->nb_streams; ++i) {
        const AVStream* st = ff_->fmt->streams[i];
        const AVCodecParameters* cp = st->codecpar;
        if (cp->codec_type != AVMEDIA_TYPE_AUDIO) continue;
        AudioTrack t;
        t.id = int(i);
        t.language = meta(st->metadata, "language");
        if (t.language == "und") t.language.clear();
        t.title = meta(st->metadata, "title");
        if (t.title.empty()) t.title = meta(st->metadata, "handler_name");  // MP4: often "SoundHandler": dropped below
        if (t.title == "SoundHandler" || t.title == "Sound Media Handler") t.title.clear();
        t.codec = avcodec_get_name(cp->codec_id);
        t.channels = cp->ch_layout.nb_channels;
        t.sample_rate = cp->sample_rate;
        t.is_default = st->disposition & AV_DISPOSITION_DEFAULT;
        tracks.push_back(std::move(t));
    }
    return tracks;
}

int FfmpegFileSource::default_audio_track() const
{
    const int i = av_find_best_stream(ff_->fmt, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    return i >= 0 ? i : -1;
}

std::vector<Chapter> FfmpegFileSource::chapters() const
{
    const AVFormatContext* fmt = ff_->fmt;
    const AVStream* vs = fmt->streams[ff_->stream];
    const double video_start = vs->start_time != AV_NOPTS_VALUE ? double(vs->start_time) * av_q2d(vs->time_base) : 0;
    std::vector<Chapter> out;
    for (unsigned i = 0; i < fmt->nb_chapters; ++i) {
        const AVChapter* c = fmt->chapters[i];
        Chapter ch;
        ch.start_s = std::max(0.0, double(c->start) * av_q2d(c->time_base) - video_start);
        ch.end_s = std::max(ch.start_s, double(c->end) * av_q2d(c->time_base) - video_start);
        if (const AVDictionaryEntry* e = av_dict_get(c->metadata, "title", nullptr, 0); e && e->value) ch.title = e->value;
        out.push_back(std::move(ch));
    }
    std::stable_sort(out.begin(), out.end(), [](const Chapter& a, const Chapter& b) { return a.start_s < b.start_s; });
    return out;
}

std::shared_ptr<subs::Decoder> FfmpegFileSource::start_subtitles(int index)
{
    stop_subtitles();
    if (index < 0 || index >= int(ff_->fmt->nb_streams) || ff_->fmt->streams[index]->codecpar->codec_type != AVMEDIA_TYPE_SUBTITLE)
        return nullptr;
    const AVStream* st = ff_->fmt->streams[index];
    auto d = std::make_shared<subs::Decoder>(st->codecpar, st->time_base, int(info_.width), int(info_.height));
    {
        std::lock_guard l(sub_mutex_);
        sub_decoder_ = d;
    }
    sub_stream_ = index;
    return d;
}

void FfmpegFileSource::stop_subtitles()
{
    sub_stream_ = -1;
    std::lock_guard l(sub_mutex_);
    sub_decoder_.reset();
}

FfmpegFileSource::~FfmpegFileSource()
{
    stop_thread();
    ff_.reset();  // the decoder uses stream_: free it first
    if (ctx_) {
        cuCtxSetCurrent(ctx_);
        gpu_pool_.clear();
        thumb_dev_ = {};
    }
    if (stream_) cuStreamDestroy(stream_);
}

void FfmpegFileSource::start_thread()
{
    stop_ = false;
    queue_.reopen();
    thread_ = std::thread([this] { decode_loop(); });
}

void FfmpegFileSource::stop_thread()
{
    stop_ = true;
    queue_.close();
    if (thread_.joinable()) thread_.join();
}

void FfmpegFileSource::seek(double seconds)
{
    stop_thread();
    Ffmpeg& f = *ff_;
    AVStream* st = f.fmt->streams[f.stream];
    const int64_t index = std::max<int64_t>(0, std::llround(seconds * info_.fps));  // playback frame number
    f.first_wanted = index * opts_.source_step;                                     // file frame number
    f.decoded = 0;
    f.resync = f.first_wanted > 0;
    const int64_t start = st->start_time != AV_NOPTS_VALUE ? st->start_time : 0;
    const int64_t ts = start + av_rescale_q(f.first_wanted, av_inv_q(av_d2q(f.native_fps, 1 << 20)), st->time_base);
    if (f.first_wanted == 0) {
        av_seek_frame(f.fmt, f.stream, start, AVSEEK_FLAG_BACKWARD);
    } else if (av_seek_frame(f.fmt, f.stream, ts, AVSEEK_FLAG_BACKWARD) < 0) {
        log::warn("seek to {:.3f} s failed; decoding from the start", seconds);
        av_seek_frame(f.fmt, f.stream, start, AVSEEK_FLAG_BACKWARD);
    }
    avcodec_flush_buffers(f.dec);
    cuts_.reset();
    start_thread();
}

std::optional<DecodedFrame> FfmpegFileSource::next() { return queue_.pop(); }

void FfmpegFileSource::recycle(DecodedFrame&& frame)
{
    std::lock_guard l(pool_mutex_);
    if (!frame.rgba.empty() && pool_.size() < 8) pool_.push_back(std::move(frame.rgba));
    if (frame.gpu_rgba && gpu_pool_.size() < 8) gpu_pool_.push_back(std::move(frame.gpu_rgba));
}

bool FfmpegFileSource::convert_on_gpu(AVFrame* fr, DecodedFrame& out)
{
    auto* frames = reinterpret_cast<AVHWFramesContext*>(fr->hw_frames_ctx->data);
    int bytes = 0;
    switch (frames->sw_format) {
        case AV_PIX_FMT_NV12: bytes = 1; break;
        case AV_PIX_FMT_P010:
        case AV_PIX_FMT_P016: bytes = 2; break;
        default:
            if (!warned_format_) {
                log::info("{} frames: colour conversion on the CPU", av_get_pix_fmt_name(frames->sw_format));
                warned_format_ = true;
            }
            return false;
    }
    const uint32_t w = uint32_t(fr->width), h = uint32_t(fr->height);
    const size_t bytes_rgba = size_t(w) * h * 4;
    {
        std::lock_guard l(pool_mutex_);
        while (!gpu_pool_.empty() && !out.gpu_rgba) {
            if (gpu_pool_.back().size() == bytes_rgba) out.gpu_rgba = std::move(gpu_pool_.back());
            gpu_pool_.pop_back();
        }
    }
    if (!out.gpu_rgba) out.gpu_rgba = gpu::CudaBuffer(bytes_rgba);

    int cs = sws_colorspace(fr->colorspace);
    if (cs < 0) cs = h >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601;
    auto matrix = cs == SWS_CS_ITU709 ? gpu::ColorMatrix::Bt709 : cs == SWS_CS_BT2020 ? gpu::ColorMatrix::Bt2020 : gpu::ColorMatrix::Bt601;
    const bool full = fr->color_range == AVCOL_RANGE_JPEG;
    kernels_->yuv420sp_to_rgba(CUdeviceptr(fr->data[0]), size_t(fr->linesize[0]), CUdeviceptr(fr->data[1]),
                               size_t(fr->linesize[1]), out.gpu_rgba.ptr(), size_t(w) * 4, int(w), int(h), bytes, matrix,
                               full, stream_);
    if (detect_cuts_) {
        // 1/4-size luma thumbnail (4x4 averages): the only thing copied to the CPU.
        const int tw = int((w + 3) / 4), th = int((h + 3) / 4);
        if (thumb_dev_.size() != size_t(tw) * th) {
            thumb_dev_ = gpu::CudaBuffer(size_t(tw) * th);
            thumb_host_.resize(size_t(tw) * th);
        }
        kernels_->luma_thumbnail(CUdeviceptr(fr->data[0]), size_t(fr->linesize[0]), int(w), int(h), bytes, 4, full,
                                 thumb_dev_.ptr(), tw, th, stream_);
        NITID_CU(cuMemcpyDtoHAsync(thumb_host_.data(), thumb_dev_.ptr(), thumb_host_.size(), stream_));
        NITID_CU(cuStreamSynchronize(stream_));
        out.scene_cut = cuts_.push_luma(thumb_host_.data(), uint32_t(tw), uint32_t(th));
    } else {
        NITID_CU(cuStreamSynchronize(stream_));
    }
    out.width = w;
    out.height = h;
    return true;
}

void FfmpegFileSource::decode_loop()
{
    Ffmpeg& f = *ff_;
    if (ctx_) cuCtxSetCurrent(ctx_);
    bool eof = false;
    AVStream* st = f.fmt->streams[f.stream];
    const int64_t start_ts = st->start_time != AV_NOPTS_VALUE ? st->start_time : 0;
    auto handle_frame = [&](AVFrame* fr) -> bool {
        auto t0 = SteadyClock::now();
        if (f.resync) {
            // First frame after a seek: its timestamp says which file frame it is.
            f.resync = false;
            if (fr->best_effort_timestamp != AV_NOPTS_VALUE)
                f.decoded = std::llround(double(fr->best_effort_timestamp - start_ts) * av_q2d(st->time_base) * f.native_fps);
            else
                f.decoded = f.first_wanted;  // no timestamps: trust the seek
        }
        const int64_t n = f.decoded++;
        if (n < f.first_wanted) return true;  // before the seek target: decoded, not delivered
        bool keep = (n % opts_.source_step) == 0;
        if (!keep) return true;
        AVFrame* src = fr;
        if (fr->format == AV_PIX_FMT_CUDA && ctx_) {
            DecodedFrame out;
            bool done = false;
            try {
                done = convert_on_gpu(fr, out);
            } catch (const std::exception& e) {
                log::error("GPU colour conversion failed: {}", e.what());
                return false;
            }
            if (done) {
                out.index = n / opts_.source_step;
                out.time_s = double(out.index) / info_.fps;
                if (out.scene_cut)
                    log::debug("scene cut at frame {} (histogram {:.2f}, thumbnail {:.2f})", out.index, cuts_.last_score(),
                               cuts_.last_thumb_score());
                out.decode_ms = ms_since(t0);
                return queue_.push(std::move(out));
            }
        }
        if (fr->format == AV_PIX_FMT_CUDA) {
            av_frame_unref(f.sw);
            int e = av_hwframe_transfer_data(f.sw, fr, 0);
            if (e < 0) {
                log::error("NVDEC frame download failed: {}", av_err(e));
                return false;
            }
            f.sw->colorspace = fr->colorspace;
            f.sw->color_range = fr->color_range;
            src = f.sw;
        }
        auto fmt = AVPixelFormat(src->format);
        if (!f.sws || fmt != f.sws_fmt || src->width != f.sws_w || src->height != f.sws_h) {
            sws_freeContext(f.sws);
            f.sws = sws_alloc_context();
            av_opt_set_int(f.sws, "srcw", src->width, 0);
            av_opt_set_int(f.sws, "srch", src->height, 0);
            av_opt_set_int(f.sws, "src_format", fmt, 0);
            av_opt_set_int(f.sws, "dstw", src->width, 0);
            av_opt_set_int(f.sws, "dsth", src->height, 0);
            av_opt_set_int(f.sws, "dst_format", AV_PIX_FMT_RGBA, 0);
            av_opt_set_int(f.sws, "sws_flags", SWS_BILINEAR | SWS_ACCURATE_RND, 0);
            av_opt_set_int(f.sws, "threads", 8, 0);
            if (sws_init_context(f.sws, nullptr, nullptr) < 0) {
                log::error("Can't convert {} to RGBA", av_get_pix_fmt_name(fmt));
                return false;
            }
            int cs = sws_colorspace(src->colorspace);
            if (cs < 0) cs = src->height >= 720 ? SWS_CS_ITU709 : SWS_CS_ITU601;
            int full_range = src->color_range == AVCOL_RANGE_JPEG ? 1 : 0;
            sws_setColorspaceDetails(f.sws, sws_getCoefficients(cs), full_range, sws_getCoefficients(SWS_CS_DEFAULT), 1, 0,
                                     1 << 16, 1 << 16);
            f.sws_fmt = fmt, f.sws_w = src->width, f.sws_h = src->height;
            log::debug("colour conversion: {} {}x{} -> RGBA", av_get_pix_fmt_name(fmt), src->width, src->height);
        }
        DecodedFrame out;
        out.width = uint32_t(src->width);
        out.height = uint32_t(src->height);
        {
            std::lock_guard l(pool_mutex_);
            if (!pool_.empty()) {
                out.rgba = std::move(pool_.back());
                pool_.pop_back();
            }
        }
        out.rgba.resize(size_t(out.width) * out.height * 4);
        uint8_t* dst[4] = {out.rgba.data(), nullptr, nullptr, nullptr};
        int dst_stride[4] = {int(out.width * 4), 0, 0, 0};
        sws_scale(f.sws, src->data, src->linesize, 0, src->height, dst, dst_stride);
        out.index = n / opts_.source_step;
        out.time_s = double(out.index) / info_.fps;
        out.scene_cut = detect_cuts_ && cuts_.push(out.rgba.data(), out.width, out.height);
        if (out.scene_cut)
            log::debug("scene cut at frame {} (histogram {:.2f}, thumbnail {:.2f})", out.index, cuts_.last_score(),
                       cuts_.last_thumb_score());
        out.decode_ms = ms_since(t0);
        return queue_.push(std::move(out));
    };

    while (!stop_ && !eof) {
        int e = av_read_frame(f.fmt, f.pkt);
        if (e < 0) {
            eof = true;
            avcodec_send_packet(f.dec, nullptr);  // flush
        } else if (f.pkt->stream_index != f.stream) {
            if (f.pkt->stream_index == sub_stream_) {
                std::shared_ptr<subs::Decoder> d;
                {
                    std::lock_guard l(sub_mutex_);
                    d = sub_decoder_;
                }
                if (d) d->decode(f.pkt);
            }
            av_packet_unref(f.pkt);
            continue;
        } else {
            avcodec_send_packet(f.dec, f.pkt);
            av_packet_unref(f.pkt);
        }
        while (!stop_) {
            e = avcodec_receive_frame(f.dec, f.frame);
            if (e == AVERROR(EAGAIN) || e == AVERROR_EOF) break;
            if (e < 0) {
                log::error("decode error: {}", av_err(e));
                break;
            }
            bool ok = handle_frame(f.frame);
            av_frame_unref(f.frame);
            if (!ok) {
                stop_ = true;
                break;
            }
        }
    }
    queue_.finish();
}

} // namespace nitid::input
