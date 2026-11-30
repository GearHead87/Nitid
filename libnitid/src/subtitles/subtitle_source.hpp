#pragma once

// Subtitles from FFmpeg: the tracks a file has (and the fonts it carries), decoding a track's packets into events,
// and loading external subtitle files.
//  - Embedded tracks come from the video's own demuxer (FfmpegFileSource hands their packets over, so the file is
//    read once); a Decoder turns packets into events on that thread and queues them for the render thread.
//  - External files are read whole when loaded (text files converted to UTF-8 first: UTF-8 / UTF-16 by BOM or
//    validity, else the chosen encoding).
// Text formats come out as ASS events (FFmpeg's decoders convert SRT, WebVTT, mov_text ... to ASS), drawn by libass;
// picture formats (PGS, VobSub, DVB) as RGBA rectangles on the subtitle's canvas.
#include <nitid/subtitles.hpp>

#include <atomic>
#include <cstdint>
#include <memory>
#include <thread>
#include <mutex>
#include <string>
#include <vector>

struct AVPacket;
struct AVFormatContext;
struct AVCodecParameters;
struct AVRational;

namespace nitid::subs {

struct TextEvent {
    int64_t start_ms = 0, end_ms = 0;
    std::string fields;  // the ASS event after ReadOrder: "Layer,Style,Name,MarginL,MarginR,MarginV,Effect,Text"
};

struct BitmapRect {
    int x = 0, y = 0, w = 0, h = 0;  // on the canvas
    std::vector<uint8_t> rgba;       // premultiplied
};

struct BitmapEvent {
    int64_t start_ms = 0;
    int64_t end_ms = -1;  // -1: until the next event (PGS / VobSub often only say when the next one starts)
    std::vector<BitmapRect> rects;  // empty: clears the screen
};

struct Font {
    std::string name;
    std::vector<uint8_t> data;
};

// What a track needs before its events: libass's header (ASS / SSA: the file's [Script Info] + [V4+ Styles]; other
// text formats: none, the renderer makes its own), and for picture subtitles the canvas size.
struct TrackFormat {
    bool bitmap = false;
    bool ass = false;           // ASS / SSA with its own styles
    std::string header;         // ASS header (only when ass)
    int canvas_w = 0, canvas_h = 0;
};

// An open file's subtitle tracks (ids = stream indexes) and its attached fonts.
std::vector<SubtitleTrack> list_tracks(const AVFormatContext* fmt, std::vector<Font>* fonts);

// Decodes one stream's packets. Thread-safe: decode() on the demuxer's thread, take() on the render thread.
class Decoder {
public:
    // codecpar / time_base: the stream's. Throws nitid::Error if FFmpeg has no decoder for it.
    Decoder(const AVCodecParameters* codecpar, AVRational time_base, int video_w, int video_h);
    ~Decoder();
    Decoder(const Decoder&) = delete;
    Decoder& operator=(const Decoder&) = delete;

    const TrackFormat& format() const { return format_; }
    void decode(const AVPacket* pkt);
    void take(std::vector<TextEvent>& text, std::vector<BitmapEvent>& bitmaps);

private:
    struct Ffmpeg;
    std::unique_ptr<Ffmpeg> ff_;
    TrackFormat format_;
    std::mutex mutex_;
    std::vector<TextEvent> text_;
    std::vector<BitmapEvent> bitmaps_;
};

// After a seek (or choosing a track while playing), the video's demuxer starts at a keyframe, past lines that began
// earlier and are still on screen. Backfill reads that stream again on its own thread, from `from_s` to `to_s`, with
// its own demuxer and decoder (the renderer skips lines it already has).
class Backfill {
public:
    Backfill(const std::string& path, int stream, double from_s, double to_s, int video_w, int video_h);
    ~Backfill();  // stops the thread
    Backfill(const Backfill&) = delete;
    Backfill& operator=(const Backfill&) = delete;
    void wait();  // until it has read everything
    // When finished: its events (once). False while still reading.
    bool take(std::vector<TextEvent>& text, std::vector<BitmapEvent>& bitmaps);

private:
    std::thread thread_;
    std::atomic<bool> stop_{false}, done_{false};
    bool taken_ = false;
    std::vector<TextEvent> text_;
    std::vector<BitmapEvent> bitmaps_;
};

// A whole external file. Throws nitid::Error with a readable reason.
struct ExternalSubtitles {
    SubtitleTrack track;
    TrackFormat format;
    std::vector<TextEvent> text;
    std::vector<BitmapEvent> bitmaps;
};
ExternalSubtitles load_external(const std::string& path, const std::string& encoding, int video_w, int video_h);

// Text bytes -> UTF-8: "auto" = keep UTF-8 (BOM dropped), convert UTF-16 (BOM), else Windows-1252; or an iconv
// name. Returns false (and *error) if the conversion fails.
bool to_utf8(const std::string& bytes, const std::string& encoding, std::string& out, std::string* error);

} // namespace nitid::subs
