#include "subtitles/subtitle_source.hpp"

#include "core/check.hpp"
#include "core/log.hpp"

extern "C" {
#include <libavcodec/avcodec.h>
#include <libavformat/avformat.h>
#include <libavutil/mem.h>
}

#include <iconv.h>

#include <algorithm>
#include <cerrno>
#include <cstring>
#include <filesystem>
#include <format>
#include <fstream>
#include <iterator>

namespace nitid::subs {

namespace fs = std::filesystem;

namespace {

std::string av_err(int e)
{
    char b[AV_ERROR_MAX_STRING_SIZE] = {};
    av_strerror(e, b, sizeof b);
    return b;
}

std::string meta(AVDictionary* d, const char* key)
{
    const AVDictionaryEntry* e = av_dict_get(d, key, nullptr, 0);
    return e && e->value ? e->value : "";
}

bool is_text_codec(AVCodecID id)
{
    const AVCodecDescriptor* d = avcodec_descriptor_get(id);
    return d && (d->props & AV_CODEC_PROP_TEXT_SUB);
}

bool valid_utf8(const std::string& s)
{
    size_t i = 0;
    while (i < s.size()) {
        const auto c = uint8_t(s[i]);
        const int n = c < 0x80 ? 0 : (c >> 5) == 6 ? 1 : (c >> 4) == 14 ? 2 : (c >> 3) == 30 ? 3 : -1;
        if (n < 0 || i + size_t(n) >= s.size()) return false;  // bad lead byte, or cut off at the end
        for (int k = 1; k <= n; ++k)
            if ((uint8_t(s[i + size_t(k)]) >> 6) != 2) return false;
        i += size_t(n) + 1;
    }
    return true;
}

bool iconv_to_utf8(const std::string& in, const std::string& from, std::string& out, std::string* error)
{
    iconv_t cd = iconv_open("UTF-8", from.c_str());
    if (cd == iconv_t(-1)) {
        if (error) *error = "unknown text encoding \"" + from + "\"";
        return false;
    }
    out.assign(in.size() * 4 + 16, '\0');
    char* src = const_cast<char*>(in.data());
    size_t src_left = in.size();
    char* dst = out.data();
    size_t dst_left = out.size();
    const size_t r = iconv(cd, &src, &src_left, &dst, &dst_left);
    iconv_close(cd);
    if (r == size_t(-1)) {
        if (error) *error = std::format("the text isn't valid {} (at byte {})", from, in.size() - src_left);
        return false;
    }
    out.resize(out.size() - dst_left);
    return true;
}

// A memory buffer as FFmpeg input.
struct MemoryInput {
    std::string data;
    size_t pos = 0;
    static int read(void* opaque, uint8_t* buf, int size)
    {
        auto* m = static_cast<MemoryInput*>(opaque);
        const size_t n = std::min(size_t(size), m->data.size() - m->pos);
        if (n == 0) return AVERROR_EOF;
        std::memcpy(buf, m->data.data() + m->pos, n);
        m->pos += n;
        return int(n);
    }
    static int64_t seek(void* opaque, int64_t offset, int whence)
    {
        auto* m = static_cast<MemoryInput*>(opaque);
        if (whence & AVSEEK_SIZE) return int64_t(m->data.size());
        int64_t p = (whence & 3) == SEEK_CUR ? int64_t(m->pos) + offset : (whence & 3) == SEEK_END ? int64_t(m->data.size()) + offset : offset;
        if (p < 0 || p > int64_t(m->data.size())) return -1;
        m->pos = size_t(p);
        return p;
    }
};

// "Movie.en.srt" -> "en", "Movie.eng.forced.ass" -> "eng"; "" if there is none.
std::string language_from_name(const fs::path& p, bool* forced)
{
    std::string stem = p.stem().string();
    std::vector<std::string> parts;
    for (size_t a = 0, b; a <= stem.size(); a = b + 1) {
        b = stem.find('.', a);
        if (b == std::string::npos) b = stem.size();
        parts.push_back(stem.substr(a, b - a));
    }
    if (forced) *forced = false;
    for (size_t i = parts.size(); i-- > 1;) {
        std::string s = parts[i];
        std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
        if (s == "forced") {
            if (forced) *forced = true;
            continue;
        }
        if (s == "sdh" || s == "cc" || s == "hi") continue;
        const std::string base = s.substr(0, s.find('-'));
        if ((base.size() == 2 || base.size() == 3) && std::all_of(base.begin(), base.end(), [](char c) { return c >= 'a' && c <= 'z'; }))
            return s;
        break;
    }
    return {};
}

} // namespace

bool to_utf8(const std::string& bytes, const std::string& encoding, std::string& out, std::string* error)
{
    auto starts = [&](std::initializer_list<int> b) {
        size_t i = 0;
        for (int v : b)
            if (i >= bytes.size() || uint8_t(bytes[i++]) != v) return false;
        return true;
    };
    if (starts({0xEF, 0xBB, 0xBF})) {
        out = bytes.substr(3);
        return true;
    }
    if (starts({0xFF, 0xFE})) return iconv_to_utf8(bytes.substr(2), "UTF-16LE", out, error);
    if (starts({0xFE, 0xFF})) return iconv_to_utf8(bytes.substr(2), "UTF-16BE", out, error);
    if (encoding.empty() || encoding == "auto") {
        if (valid_utf8(bytes)) {
            out = bytes;
            return true;
        }
        return iconv_to_utf8(bytes, "WINDOWS-1252", out, error);
    }
    if (encoding == "UTF-8") {
        out = bytes;
        return true;
    }
    return iconv_to_utf8(bytes, encoding, out, error);
}

std::vector<SubtitleTrack> list_tracks(const AVFormatContext* fmt, std::vector<Font>* fonts)
{
    std::vector<SubtitleTrack> tracks;
    for (unsigned i = 0; i < fmt->nb_streams; ++i) {
        AVStream* st = fmt->streams[i];
        const AVCodecParameters* cp = st->codecpar;
        if (cp->codec_type == AVMEDIA_TYPE_SUBTITLE) {
            SubtitleTrack t;
            t.id = int(i);
            t.language = meta(st->metadata, "language");
            if (t.language == "und") t.language.clear();
            t.title = meta(st->metadata, "title");
            t.codec = avcodec_get_name(cp->codec_id);
            t.bitmap = !is_text_codec(cp->codec_id);
            t.is_default = st->disposition & AV_DISPOSITION_DEFAULT;
            t.forced = st->disposition & AV_DISPOSITION_FORCED;
            tracks.push_back(std::move(t));
        } else if (cp->codec_type == AVMEDIA_TYPE_ATTACHMENT && fonts && cp->extradata && cp->extradata_size > 0) {
            const std::string name = meta(st->metadata, "filename"), mime = meta(st->metadata, "mimetype");
            std::string ext = fs::path(name).extension().string();
            std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });
            if (mime.find("font") != std::string::npos || ext == ".ttf" || ext == ".otf" || ext == ".ttc")
                fonts->push_back({name, std::vector<uint8_t>(cp->extradata, cp->extradata + cp->extradata_size)});
        }
    }
    return tracks;
}

struct Decoder::Ffmpeg {
    AVCodecContext* dec = nullptr;
    int canvas_w = 0, canvas_h = 0;
    ~Ffmpeg() { avcodec_free_context(&dec); }
};

Decoder::Decoder(const AVCodecParameters* cp, AVRational time_base, int video_w, int video_h) : ff_(std::make_unique<Ffmpeg>())
{
    const AVCodec* codec = avcodec_find_decoder(cp->codec_id);
    if (!codec) failf("subtitles: this build of FFmpeg can't decode {}", avcodec_get_name(cp->codec_id));
    ff_->dec = avcodec_alloc_context3(codec);
    avcodec_parameters_to_context(ff_->dec, cp);
    ff_->dec->pkt_timebase = time_base;
    if (int e = avcodec_open2(ff_->dec, codec, nullptr); e < 0) failf("subtitles: can't open the {} decoder: {}", codec->name, av_err(e));
    format_.bitmap = !is_text_codec(cp->codec_id);
    format_.ass = cp->codec_id == AV_CODEC_ID_ASS || cp->codec_id == AV_CODEC_ID_SSA;
    if (format_.ass && cp->extradata && cp->extradata_size > 0)
        format_.header.assign(reinterpret_cast<const char*>(cp->extradata), size_t(cp->extradata_size));
    format_.canvas_w = cp->width > 0 ? cp->width : (ff_->dec->width > 0 ? ff_->dec->width : video_w);
    format_.canvas_h = cp->height > 0 ? cp->height : (ff_->dec->height > 0 ? ff_->dec->height : video_h);
}

Decoder::~Decoder() = default;

void Decoder::decode(const AVPacket* pkt)
{
    AVSubtitle sub{};
    int got = 0;
    if (avcodec_decode_subtitle2(ff_->dec, &sub, &got, pkt) < 0 || !got) return;
    int64_t base_ms = sub.pts != AV_NOPTS_VALUE ? sub.pts / 1000
                      : pkt->pts != AV_NOPTS_VALUE ? av_rescale_q(pkt->pts, ff_->dec->pkt_timebase, {1, 1000})
                                                   : 0;
    const int64_t start = base_ms + sub.start_display_time;
    int64_t end = -1;
    if (sub.end_display_time > sub.start_display_time && sub.end_display_time != UINT32_MAX) end = base_ms + sub.end_display_time;
    else if (pkt->duration > 0) end = start + av_rescale_q(pkt->duration, ff_->dec->pkt_timebase, {1, 1000});

    std::vector<TextEvent> text;
    BitmapEvent bmp;
    bmp.start_ms = start;
    bmp.end_ms = end;
    for (unsigned i = 0; i < sub.num_rects; ++i) {
        const AVSubtitleRect* r = sub.rects[i];
        if (r->type == SUBTITLE_ASS && r->ass) {
            std::string line = r->ass;
            const size_t comma = line.find(',');  // drop ReadOrder: the renderer numbers events itself
            if (comma == std::string::npos) continue;
            while (!line.empty() && (line.back() == '\n' || line.back() == '\r')) line.pop_back();
            text.push_back({start, end > start ? end : start + 5000, line.substr(comma + 1)});
        } else if (r->type == SUBTITLE_BITMAP && r->w > 0 && r->h > 0 && r->data[0] && r->data[1]) {
            BitmapRect br{r->x, r->y, r->w, r->h, std::vector<uint8_t>(size_t(r->w) * r->h * 4)};
            const auto* pal = reinterpret_cast<const uint32_t*>(r->data[1]);
            for (int y = 0; y < r->h; ++y)
                for (int x = 0; x < r->w; ++x) {
                    const uint32_t c = pal[r->data[0][size_t(y) * r->linesize[0] + x]];  // 0xAARRGGBB
                    const uint32_t a = c >> 24;
                    uint8_t* o = &br.rgba[(size_t(y) * r->w + x) * 4];
                    o[0] = uint8_t(((c >> 16) & 255) * a / 255);
                    o[1] = uint8_t(((c >> 8) & 255) * a / 255);
                    o[2] = uint8_t((c & 255) * a / 255);
                    o[3] = uint8_t(a);
                }
            bmp.rects.push_back(std::move(br));
        }
    }
    const bool bitmap = format_.bitmap;
    avsubtitle_free(&sub);
    std::lock_guard l(mutex_);
    if (bitmap) bitmaps_.push_back(std::move(bmp));
    else for (auto& t : text) text_.push_back(std::move(t));
}

void Decoder::take(std::vector<TextEvent>& text, std::vector<BitmapEvent>& bitmaps)
{
    std::lock_guard l(mutex_);
    for (auto& t : text_) text.push_back(std::move(t));
    for (auto& b : bitmaps_) bitmaps.push_back(std::move(b));
    text_.clear();
    bitmaps_.clear();
}

Backfill::Backfill(const std::string& path, int stream, double from_s, double to_s, int video_w, int video_h)
{
    thread_ = std::thread([=, this] {
        AVFormatContext* fmt = nullptr;
        if (avformat_open_input(&fmt, path.c_str(), nullptr, nullptr) < 0) {
            done_ = true;
            return;
        }
        try {
            if (stream < 0 || stream >= int(fmt->nb_streams)) throw Error("no such stream");
            AVStream* st = fmt->streams[stream];
            Decoder dec(st->codecpar, st->time_base, video_w, video_h);
            av_seek_frame(fmt, -1, int64_t(std::max(0.0, from_s) * AV_TIME_BASE), AVSEEK_FLAG_BACKWARD);
            AVPacket* pkt = av_packet_alloc();
            // Every stream's packets come by (interleaved by time): stop at the first one past to_s.
            while (!stop_ && av_read_frame(fmt, pkt) >= 0) {
                const AVStream* ps = fmt->streams[pkt->stream_index];
                const double t = pkt->pts != AV_NOPTS_VALUE ? pkt->pts * av_q2d(ps->time_base) : -1;
                if (pkt->stream_index == stream) dec.decode(pkt);
                av_packet_unref(pkt);
                if (t > to_s) break;
            }
            av_packet_free(&pkt);
            dec.take(text_, bitmaps_);
        } catch (const std::exception& e) {
            log::debug("subtitles: reading back failed: {}", e.what());
        }
        avformat_close_input(&fmt);
        done_ = true;
    });
}

Backfill::~Backfill()
{
    stop_ = true;
    if (thread_.joinable()) thread_.join();
}

void Backfill::wait()
{
    if (thread_.joinable()) thread_.join();
}

bool Backfill::take(std::vector<TextEvent>& text, std::vector<BitmapEvent>& bitmaps)
{
    if (!done_ || taken_) return false;
    if (thread_.joinable()) thread_.join();
    taken_ = true;
    for (auto& t : text_) text.push_back(std::move(t));
    for (auto& b : bitmaps_) bitmaps.push_back(std::move(b));
    return true;
}

ExternalSubtitles load_external(const std::string& path, const std::string& encoding, int video_w, int video_h)
{
    const fs::path p(path);
    std::error_code ec;
    if (!fs::is_regular_file(p, ec)) failf("subtitles: {} isn't a file", path);
    if (fs::file_size(p, ec) > 64u << 20) failf("subtitles: {} is too big for a subtitle file", p.filename().string());
    std::string ext = p.extension().string();
    std::transform(ext.begin(), ext.end(), ext.begin(), [](unsigned char c) { return char(std::tolower(c)); });

    ExternalSubtitles out;
    out.track.external = true;
    out.track.path = path;
    out.track.title = p.filename().string();
    out.track.language = language_from_name(p, &out.track.forced);

    // Picture formats by path (VobSub: the .idx, FFmpeg finds the .sub next to it); text files through memory, in UTF-8.
    const bool by_path = ext == ".sup" || ext == ".idx";
    MemoryInput mem;
    AVFormatContext* fmt = avformat_alloc_context();
    AVIOContext* io = nullptr;
    if (!by_path) {
        std::ifstream f(path, std::ios::binary);
        std::string bytes((std::istreambuf_iterator<char>(f)), std::istreambuf_iterator<char>());
        if (ext == ".sub" && bytes.size() > 4 && uint8_t(bytes[0]) == 0 && uint8_t(bytes[1]) == 0 && uint8_t(bytes[2]) == 1)
            failf("subtitles: {} is a VobSub picture file: open its .idx file", p.filename().string());
        std::string err;
        if (!to_utf8(bytes, encoding, mem.data, &err)) failf("subtitles: {}: {}", p.filename().string(), err);
        auto* buf = static_cast<unsigned char*>(av_malloc(65536));
        io = avio_alloc_context(buf, 65536, 0, &mem, &MemoryInput::read, nullptr, &MemoryInput::seek);
        fmt->pb = io;
    }
    struct Cleanup {
        AVFormatContext** fmt;
        AVIOContext** io;
        ~Cleanup()
        {
            avformat_close_input(fmt);
            if (*io) {
                av_freep(&(*io)->buffer);
                avio_context_free(io);
            }
        }
    } cleanup{&fmt, &io};
    if (int e = avformat_open_input(&fmt, path.c_str(), nullptr, nullptr); e < 0)
        failf("subtitles: {} isn't a subtitle file FFmpeg can read ({})", p.filename().string(), av_err(e));
    avformat_find_stream_info(fmt, nullptr);
    int stream = -1;
    for (unsigned i = 0; i < fmt->nb_streams && stream < 0; ++i)
        if (fmt->streams[i]->codecpar->codec_type == AVMEDIA_TYPE_SUBTITLE) stream = int(i);
    if (stream < 0) failf("subtitles: no subtitles in {}", p.filename().string());
    AVStream* st = fmt->streams[stream];
    out.track.codec = avcodec_get_name(st->codecpar->codec_id);
    out.track.bitmap = !is_text_codec(st->codecpar->codec_id);
    if (out.track.language.empty()) {
        out.track.language = meta(st->metadata, "language");
        if (out.track.language == "und") out.track.language.clear();
    }
    Decoder dec(st->codecpar, st->time_base, video_w, video_h);
    out.format = dec.format();
    AVPacket* pkt = av_packet_alloc();
    while (av_read_frame(fmt, pkt) >= 0) {
        if (pkt->stream_index == stream) dec.decode(pkt);
        av_packet_unref(pkt);
    }
    av_packet_free(&pkt);
    dec.take(out.text, out.bitmaps);
    if (out.text.empty() && out.bitmaps.empty()) failf("subtitles: {} has no subtitle lines", p.filename().string());
    log::info("subtitles: loaded {} ({}, {} lines)", p.filename().string(), out.track.codec,
              out.track.bitmap ? out.bitmaps.size() : out.text.size());
    return out;
}

} // namespace nitid::subs
