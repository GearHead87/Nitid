#pragma once

// Draws the selected subtitle track for a moment of the video into one premultiplied RGBA image (the bounding box
// of what is visible), at the size of the frame it goes on: the window (drawn over the finished picture, after
// upscaling and frame generation) or a recording / camera / export frame (burn-in).
//  - Text tracks: libass. ASS / SSA keep the file's styles (size and position still adjustable) unless
//    SubtitleStyle::own_style_for_ass; every other text format (FFmpeg converts it to ASS events) gets a header
//    made from the SubtitleStyle.
//  - Picture tracks (PGS, VobSub): their rectangles scaled from the subtitle canvas onto the video.
// Not thread-safe: the render thread owns it (events from the demuxer thread come in through add()).
#include "pipeline/frame_layout.hpp"
#include "subtitles/subtitle_source.hpp"

#include <nitid/subtitles.hpp>

#include <cstdint>
#include <memory>
#include <set>
#include <string>
#include <tuple>
#include <vector>

namespace nitid::subs {

struct Image {
    int x = 0, y = 0, w = 0, h = 0;  // where it goes in the frame (pixels)
    std::vector<uint8_t> rgba;       // w * h, premultiplied
    uint64_t version = 0;            // changes whenever the pixels or the place change
    bool empty() const { return w <= 0 || h <= 0; }
};

class Renderer {
public:
    enum View { Window = 0, BurnIn = 1, kViews = 2 };

    Renderer();
    ~Renderer();
    Renderer(const Renderer&) = delete;
    Renderer& operator=(const Renderer&) = delete;

    void add_fonts(const std::vector<Font>& fonts);  // fonts the video file carries (ASS typesetting)
    // A new track (forgets the old one's events). video_w / video_h: the video's size (aspect of the script).
    void set_track(const TrackFormat& format, int video_w, int video_h);
    void clear_track();
    bool has_track() const { return has_track_; }
    void add(std::vector<TextEvent> text, std::vector<BitmapEvent> bitmaps);
    void set_style(const SubtitleStyle& s);

    // The subtitles at video time t (seconds; the style's delay is applied here) for a frame of `frame` pixels
    // with the video in `video`. The reference stays valid until the next render() of the same view.
    const Image& render(View view, double t, pipeline::Size frame, pipeline::Rect video);

private:
    void rebuild_track();
    void render_text(View view, int64_t ms, pipeline::Size frame, pipeline::Rect video, bool& changed);
    void render_bitmap(View view, int64_t ms, pipeline::Size frame, pipeline::Rect video, bool& changed);

    struct Libass;
    std::unique_ptr<Libass> ass_;
    TrackFormat format_;
    bool has_track_ = false;
    int video_w_ = 0, video_h_ = 0;
    SubtitleStyle style_;
    std::vector<TextEvent> events_;                               // every text event so far (rebuilds)
    std::set<std::tuple<int64_t, int64_t, std::string>> seen_;    // the same line again (after a seek) is skipped
    std::vector<BitmapEvent> bitmaps_;                            // sorted by start
    int read_order_ = 0;
    uint64_t versions_ = 0;
    struct ViewState {
        Image image;
        pipeline::Size frame;
        pipeline::Rect video;
        int bitmap_index = -2;  // picture subtitles: the event shown (-1: none)
        bool dirty = true;      // style / track changed
    };
    ViewState views_[kViews];
};

} // namespace nitid::subs
