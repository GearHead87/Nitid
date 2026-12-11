#include "output/recorder.hpp"

#include "core/check.hpp"
#include "core/log.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/hwcontext.h>
#include <libavutil/hwcontext_cuda.h>
#include <libavutil/opt.h>
}

#include <cmath>
#include <filesystem>
#include <format>

namespace nitid::output {

namespace {

std::string av_err(int e)
{
    char b[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(e, b, sizeof b);
    return b;
}

const char* encoder_name(VideoCodec c)
{
    switch (c) {
        case VideoCodec::H264: return "h264_nvenc";
        case VideoCodec::Hevc: return "hevc_nvenc";
        case VideoCodec::Av1: return "av1_nvenc";
    }
    return "hevc_nvenc";
}

} // namespace

struct Recorder::Av {
    AVFormatContext* out = nullptr;
    AVCodecContext* enc = nullptr;
    AVBufferRef* device = nullptr;
    AVBufferRef* frames = nullptr;
    AVStream* vs = nullptr;
    AVPacket* pkt = nullptr;
    // sound copied from a file
    AVFormatContext* in = nullptr;
    int in_audio = -1;
    AVStream* as = nullptr;
    AVPacket* apkt = nullptr;
    bool apkt_pending = false;  // apkt holds a packet that is not written yet
    bool audio_done = false;
    int64_t audio_start = 0;    // in the input stream's time base
    bool header_written = false;

    ~Av()
    {
        if (in) avformat_close_input(&in);
        av_packet_free(&apkt);
        av_packet_free(&pkt);
        avcodec_free_context(&enc);
        av_buffer_unref(&frames);
        av_buffer_unref(&device);
        if (out) {
            if (out->pb && !(out->oformat->flags & AVFMT_NOFILE)) avio_closep(&out->pb);
            avformat_free_context(out);
        }
    }
};

Recorder::Recorder(gpu::CudaContext& cuda, gpu::Kernels& kernels, const RecorderConfig& config)
    : cuda_(cuda), kernels_(kernels), cfg_(config), av_(std::make_unique<Av>())
{
    Av& a = *av_;
    const std::string& path = cfg_.options.path;
    cfg_.width &= ~1u, cfg_.height &= ~1u;
    if (cfg_.width < 64 || cfg_.height < 64) failf("recording: frame size {}x{} too small", cfg_.width, cfg_.height);
    if (!kernels_.has_nv12()) fail("recording: the colour conversion kernel is not in this build");
    NITID_CU(cuStreamCreate(&stream_, CU_STREAM_NON_BLOCKING));

    int r = avformat_alloc_output_context2(&a.out, nullptr, nullptr, path.c_str());
    if (r < 0 || !a.out) failf("recording: can't tell the container from \"{}\" (use .mkv, .mp4 or .mov)", path);

    const AVCodec* codec = avcodec_find_encoder_by_name(encoder_name(cfg_.options.codec));
    if (!codec) failf("recording: this FFmpeg has no {} encoder", encoder_name(cfg_.options.codec));

    // FFmpeg's CUDA device on Nitid's context, frames in NV12.
    a.device = av_hwdevice_ctx_alloc(AV_HWDEVICE_TYPE_CUDA);
    if (!a.device) fail("recording: FFmpeg has no CUDA support");
    auto* dev = reinterpret_cast<AVHWDeviceContext*>(a.device->data);
    auto* cu = static_cast<AVCUDADeviceContext*>(dev->hwctx);
    cu->cuda_ctx = cuda_.ctx;
    cu->stream = stream_;
    if ((r = av_hwdevice_ctx_init(a.device)) < 0) failf("recording: CUDA device for FFmpeg: {}", av_err(r));
    a.frames = av_hwframe_ctx_alloc(a.device);
    auto* fc = reinterpret_cast<AVHWFramesContext*>(a.frames->data);
    fc->format = AV_PIX_FMT_CUDA;
    fc->sw_format = AV_PIX_FMT_NV12;
    fc->width = int(cfg_.width);
    fc->height = int(cfg_.height);
    if ((r = av_hwframe_ctx_init(a.frames)) < 0) failf("recording: CUDA frames: {}", av_err(r));

    const AVRational fps_q = av_d2q(cfg_.fps > 0 ? cfg_.fps : 60, 1'000'000);
    a.enc = avcodec_alloc_context3(codec);
    a.enc->width = int(cfg_.width);
    a.enc->height = int(cfg_.height);
    a.enc->pix_fmt = AV_PIX_FMT_CUDA;
    a.enc->hw_frames_ctx = av_buffer_ref(a.frames);
    a.enc->time_base = cfg_.constant_rate ? av_inv_q(fps_q) : AVRational{1, 90000};
    a.enc->framerate = fps_q;
    a.enc->sample_aspect_ratio = {1, 1};
    a.enc->gop_size = std::max(1, int(std::lround(cfg_.fps > 0 ? cfg_.fps * 2 : 120)));  // a keyframe every 2 s
    a.enc->color_primaries = AVCOL_PRI_BT709;
    a.enc->color_trc = AVCOL_TRC_BT709;
    a.enc->colorspace = AVCOL_SPC_BT709;
    a.enc->color_range = AVCOL_RANGE_MPEG;
    if (a.out->oformat->flags & AVFMT_GLOBALHEADER) a.enc->flags |= AV_CODEC_FLAG_GLOBAL_HEADER;
    AVDictionary* eo = nullptr;
    av_dict_set(&eo, "preset", cfg_.preset, 0);
    av_dict_set(&eo, "tune", "hq", 0);
    av_dict_set(&eo, "rc", "vbr", 0);
    if (cfg_.options.bitrate_kbps > 0) {
        a.enc->bit_rate = int64_t(cfg_.options.bitrate_kbps) * 1000;
        a.enc->rc_max_rate = a.enc->bit_rate * 2;
        a.enc->rc_buffer_size = int(a.enc->bit_rate * 2);
    } else {
        a.enc->bit_rate = 0;  // constant quality only
        av_dict_set_int(&eo, "cq", std::clamp(cfg_.options.quality, 1, cfg_.options.codec == VideoCodec::Av1 ? 63 : 51), 0);
    }
    r = avcodec_open2(a.enc, codec, &eo);
    av_dict_free(&eo);
    if (r < 0) failf("recording: can't start {} ({}): {}", encoder_name(cfg_.options.codec), cfg_.width, av_err(r));

    a.vs = avformat_new_stream(a.out, nullptr);
    avcodec_parameters_from_context(a.vs->codecpar, a.enc);
    a.vs->time_base = a.enc->time_base;
    if (cfg_.constant_rate) a.vs->avg_frame_rate = a.vs->r_frame_rate = fps_q;

    // Sound: the chosen audio stream (else the file's best), copied (no re-encoding) from audio_from_s on.
    auto pick_audio = [&]() {
        const int want = cfg_.audio_stream;
        if (want >= 0 && want < int(a.in->nb_streams) && a.in->streams[want]->codecpar->codec_type == AVMEDIA_TYPE_AUDIO) return want;
        return av_find_best_stream(a.in, AVMEDIA_TYPE_AUDIO, -1, -1, nullptr, 0);
    };
    if (cfg_.options.audio && !cfg_.audio_file.empty()) {
        if (avformat_open_input(&a.in, cfg_.audio_file.c_str(), nullptr, nullptr) == 0 && avformat_find_stream_info(a.in, nullptr) >= 0 &&
            (a.in_audio = pick_audio()) >= 0) {
            AVStream* src = a.in->streams[a.in_audio];
            a.as = avformat_new_stream(a.out, nullptr);
            avcodec_parameters_copy(a.as->codecpar, src->codecpar);
            a.as->codecpar->codec_tag = 0;
            for (const char* key : {"language", "title"})  // which track it is (0.13: it may not be the first)
                if (const AVDictionaryEntry* e = av_dict_get(src->metadata, key, nullptr, 0)) av_dict_set(&a.as->metadata, key, e->value, 0);
            a.as->time_base = src->time_base;
            a.audio_start = av_rescale_q(int64_t(std::llround(cfg_.audio_from_s * AV_TIME_BASE)), AV_TIME_BASE_Q, src->time_base);
            if (src->start_time != AV_NOPTS_VALUE) a.audio_start += src->start_time;
            av_seek_frame(a.in, a.in_audio, a.audio_start, AVSEEK_FLAG_BACKWARD);
            a.apkt = av_packet_alloc();
            audio_note_ = std::string("copied (") + avcodec_get_name(src->codecpar->codec_id) + ", from " +
                          std::format("{:.3f}", cfg_.audio_from_s) + " s)";
        } else {
            if (a.in) avformat_close_input(&a.in);
            a.in_audio = -1;
            audio_note_ = "none (the file has no sound)";
        }
    } else {
        audio_note_ = cfg_.options.audio ? "none" : "off";
    }

    if (!(a.out->oformat->flags & AVFMT_NOFILE) && (r = avio_open(&a.out->pb, path.c_str(), AVIO_FLAG_WRITE)) < 0)
        failf("recording: can't write {}: {}", path, av_err(r));
    AVDictionary* mo = nullptr;
    if (std::string(a.out->oformat->name).find("mp4") != std::string::npos || std::string(a.out->oformat->name) == "mov")
        av_dict_set(&mo, "movflags", "+faststart", 0);  // playable while downloading
    r = avformat_write_header(a.out, &mo);
    av_dict_free(&mo);
    if (r < 0) {
        std::error_code ec;
        avio_closep(&a.out->pb);
        std::filesystem::remove(path, ec);
        if (a.as)
            failf("recording: {} can't hold this video's sound ({}): use .mkv, or record without sound ({})",
                  std::filesystem::path(path).extension().string(), avcodec_get_name(a.as->codecpar->codec_id), av_err(r));
        failf("recording: can't start {}: {}", path, av_err(r));
    }
    a.header_written = true;
    a.pkt = av_packet_alloc();
    log::info("recording to {}: {} {}x{} @ {:.3f} fps, {}, sound {}", path, encoder_name(cfg_.options.codec), cfg_.width,
              cfg_.height, cfg_.fps,
              cfg_.options.bitrate_kbps > 0 ? std::to_string(cfg_.options.bitrate_kbps) + " kb/s" : "quality " + std::to_string(cfg_.options.quality),
              audio_note_);
}

Recorder::~Recorder()
{
    if (!finished_) {
        try {
            finish();
        } catch (const Error& e) {
            log::error("{}", e.what());
        }
    }
    av_.reset();  // (FFmpeg's frames use the stream)
    if (stream_) cuStreamDestroy(stream_);
}

void Recorder::add(CUdeviceptr rgba, uint32_t src_w, double t_s)
{
    Av& a = *av_;
    AVFrame* f = av_frame_alloc();
    int r = av_hwframe_get_buffer(a.frames, f, 0);
    if (r < 0) {
        av_frame_free(&f);
        failf("recording: no encoder frame: {}", av_err(r));
    }
    kernels_.rgba_to_nv12(rgba, int(src_w), int(cfg_.width), int(cfg_.height), CUdeviceptr(f->data[0]), size_t(f->linesize[0]),
                          CUdeviceptr(f->data[1]), size_t(f->linesize[1]), stream_);
    NITID_CU(cuStreamSynchronize(stream_));
    f->pts = cfg_.constant_rate ? frames_ : int64_t(std::llround(t_s * 90000.0));
    if (!cfg_.constant_rate && frames_ > 0 && f->pts <= int64_t(std::llround(last_t_ * 90000.0))) f->pts = int64_t(std::llround(last_t_ * 90000.0)) + 1;
    last_t_ = double(f->pts) / (cfg_.constant_rate ? cfg_.fps : 90000.0);
    r = avcodec_send_frame(a.enc, f);
    av_frame_free(&f);
    if (r < 0) failf("recording: encoder: {}", av_err(r));
    ++frames_;
    drain(false);
}

void Recorder::drain(bool flush)
{
    Av& a = *av_;
    for (;;) {
        int r = avcodec_receive_packet(a.enc, a.pkt);
        if (r == AVERROR(EAGAIN) || r == AVERROR_EOF) break;
        if (r < 0) failf("recording: encoder: {}", av_err(r));
        const double t = a.pkt->dts == AV_NOPTS_VALUE ? last_t_ : double(a.pkt->dts) * av_q2d(a.enc->time_base);
        write_audio_until(t);  // the sound up to this video packet (the muxer interleaves; the end stays the video's)
        av_packet_rescale_ts(a.pkt, a.enc->time_base, a.vs->time_base);
        a.pkt->stream_index = a.vs->index;
        if ((r = av_interleaved_write_frame(a.out, a.pkt)) < 0) failf("recording: writing: {}", av_err(r));
    }
    (void)flush;
}

void Recorder::write_audio_until(double t_s)
{
    Av& a = *av_;
    if (!a.in || a.audio_done) return;
    AVStream* src = a.in->streams[a.in_audio];
    const double tb = av_q2d(src->time_base);
    for (;;) {
        if (!a.apkt_pending) {
            int r = av_read_frame(a.in, a.apkt);
            if (r < 0) {
                a.audio_done = true;
                return;
            }
            if (a.apkt->stream_index != a.in_audio || a.apkt->pts == AV_NOPTS_VALUE) {
                av_packet_unref(a.apkt);
                continue;
            }
            if (a.apkt->pts < a.audio_start) {  // before the recorded part (the seek lands on the packet before)
                av_packet_unref(a.apkt);
                continue;
            }
            a.apkt_pending = true;
        }
        const double rel = double(a.apkt->pts - a.audio_start) * tb;
        if (rel >= t_s) return;  // later
        a.apkt->pts -= a.audio_start;
        if (a.apkt->dts != AV_NOPTS_VALUE) a.apkt->dts -= a.audio_start;
        av_packet_rescale_ts(a.apkt, src->time_base, a.as->time_base);
        a.apkt->stream_index = a.as->index;
        a.apkt->pos = -1;
        int r = av_interleaved_write_frame(a.out, a.apkt);  // (takes the packet's data)
        a.apkt_pending = false;
        if (r < 0) failf("recording: writing sound: {}", av_err(r));
    }
}

RecordResult Recorder::finish()
{
    Av& a = *av_;
    finished_ = true;
    avcodec_send_frame(a.enc, nullptr);
    drain(true);
    const double duration = cfg_.constant_rate ? double(frames_) / cfg_.fps : last_t_ + 1.0 / std::max(1.0, cfg_.fps);
    write_audio_until(duration);  // the rest of the sound, up to the end of the video (not past it)
    int r = av_write_trailer(a.out);
    if (a.out->pb && !(a.out->oformat->flags & AVFMT_NOFILE)) avio_closep(&a.out->pb);
    if (r < 0) failf("recording: finishing {}: {}", cfg_.options.path, av_err(r));
    RecordResult res;
    res.path = cfg_.options.path;
    res.frames = frames_;
    res.duration_s = duration;
    std::error_code ec;
    res.bytes = std::filesystem::file_size(res.path, ec);
    res.audio = audio_note_;
    log::info("recorded {}: {} frames, {:.2f} s, {:.1f} MB", res.path, res.frames, res.duration_s, double(res.bytes) / 1e6);
    return res;
}

} // namespace nitid::output
