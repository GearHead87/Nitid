#include "subtitles/subtitle_renderer.hpp"

#include "core/log.hpp"

extern "C" {
#include <ass/ass.h>
}

#include <algorithm>
#include <cmath>
#include <cstdarg>
#include <cstdio>
#include <cstring>
#include <format>

namespace nitid::subs {

namespace {

constexpr double kDefaultSize = 52;      // SubtitleStyle::size the file's own ASS sizes are compared with
constexpr double kDefaultPosition = 4;   // SubtitleStyle::position the file's own ASS positions are compared with

// RRGGBBAA (AA: FF opaque) -> ASS header colour &HAABBGGRR (AA: 00 opaque).
std::string ass_colour(uint32_t c)
{
    const uint32_t r = c >> 24, g = (c >> 16) & 255, b = (c >> 8) & 255, a = 255 - (c & 255);
    return std::format("&H{:02X}{:02X}{:02X}{:02X}", a, b, g, r);
}

// RRGGBBAA (AA: FF opaque) -> libass's in-memory colour RRGGBBTT (TT: 00 opaque).
uint32_t libass_colour(uint32_t c) { return (c & 0xFFFFFF00u) | (255 - (c & 255)); }

void ass_log(int level, const char* fmt, va_list va, void*)
{
    if (level > 2) return;  // errors and warnings only (fonts not found ...)
    char buf[512];
    std::vsnprintf(buf, sizeof buf, fmt, va);
    log::debug("libass: {}", buf);
}

// Source-over of a premultiplied colour with coverage `cov` (0..255) onto a premultiplied pixel.
inline void blend(uint8_t* d, uint32_t r, uint32_t g, uint32_t b, uint32_t a)  // r, g, b, a: premultiplied, 0..255
{
    const uint32_t inv = 255 - a;
    d[0] = uint8_t(r + (d[0] * inv + 127) / 255);
    d[1] = uint8_t(g + (d[1] * inv + 127) / 255);
    d[2] = uint8_t(b + (d[2] * inv + 127) / 255);
    d[3] = uint8_t(a + (d[3] * inv + 127) / 255);
}

} // namespace

struct Renderer::Libass {
    ASS_Library* lib = nullptr;
    ASS_Renderer* r[kViews] = {};
    ASS_Track* track = nullptr;
    std::string override_font;  // keeps ASS_Style::FontName alive
    Libass()
    {
        lib = ass_library_init();
        if (!lib) return;
        ass_set_message_cb(lib, ass_log, nullptr);
        ass_set_extract_fonts(lib, 1);  // fonts embedded in ASS files ([Fonts])
        for (auto& v : r) {
            v = ass_renderer_init(lib);
            if (!v) continue;
            ass_set_fonts(v, nullptr, "sans-serif", ASS_FONTPROVIDER_AUTODETECT, nullptr, 1);
            ass_set_hinting(v, ASS_HINTING_NONE);
            ass_set_shaper(v, ASS_SHAPING_COMPLEX);
        }
    }
    ~Libass()
    {
        if (track) ass_free_track(track);
        for (auto& v : r)
            if (v) ass_renderer_done(v);
        if (lib) ass_library_done(lib);
    }
};

Renderer::Renderer() : ass_(std::make_unique<Libass>())
{
    if (!ass_->lib) log::warn("subtitles: libass didn't start; text subtitles won't show");
}

Renderer::~Renderer() = default;

void Renderer::add_fonts(const std::vector<Font>& fonts)
{
    if (!ass_->lib || fonts.empty()) return;
    for (const auto& f : fonts) ass_add_font(ass_->lib, f.name.c_str(), reinterpret_cast<const char*>(f.data.data()), int(f.data.size()));
    for (auto* v : ass_->r)
        if (v) ass_set_fonts(v, nullptr, "sans-serif", ASS_FONTPROVIDER_AUTODETECT, nullptr, 1);
    log::info("subtitles: {} fonts from the file", fonts.size());
}

void Renderer::set_track(const TrackFormat& format, int video_w, int video_h)
{
    clear_track();
    format_ = format;
    video_w_ = video_w;
    video_h_ = video_h;
    has_track_ = true;
    rebuild_track();
}

void Renderer::clear_track()
{
    if (ass_->track) ass_free_track(ass_->track);
    ass_->track = nullptr;
    has_track_ = false;
    format_ = {};
    events_.clear();
    seen_.clear();
    bitmaps_.clear();
    read_order_ = 0;
    for (auto& v : views_) v.dirty = true, v.bitmap_index = -2, v.image = {};
}

// The libass track: the file's ASS header, or one made from the style; then every event so far.
void Renderer::rebuild_track()
{
    if (ass_->track) ass_free_track(ass_->track);
    ass_->track = nullptr;
    for (auto& v : views_) v.dirty = true;
    if (!has_track_ || format_.bitmap || !ass_->lib) return;
    ASS_Track* t = ass_new_track(ass_->lib);
    if (!t) return;
    std::string header = format_.header;
    if (!format_.ass || header.empty()) {
        const SubtitleStyle& s = style_;
        const int play_y = 1080;
        const int play_x = video_h_ > 0 ? int(std::lround(play_y * double(video_w_) / video_h_)) : 1920;
        const bool box = s.background;
        const double outline = box ? std::max(2.0, s.size * 0.12) : s.outline;
        header = std::format(
            "[Script Info]\nScriptType: v4.00+\nPlayResX: {}\nPlayResY: {}\nScaledBorderAndShadow: yes\nWrapStyle: 0\n"
            "YCbCr Matrix: None\n\n[V4+ Styles]\nFormat: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, "
            "OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, "
            "Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding\n"
            "Style: Default,{},{:.2f},{},&H000000FF,{},{},{},0,0,0,100,100,0,0,{},{:.2f},{:.2f},2,{},{},{},1\n\n"
            "[Events]\nFormat: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text\n",
            play_x, play_y, s.font.empty() ? "sans-serif" : s.font, s.size, ass_colour(s.colour),
            ass_colour(box ? s.background_colour : s.outline_colour), ass_colour(s.shadow_colour), s.bold ? -1 : 0,
            box ? 3 : 1, outline, box ? 0.0 : s.shadow, play_x / 25, play_x / 25, int(std::lround(s.position * play_y / 100)));
    }
    ass_process_codec_private(t, header.data(), int(header.size()));
    ass_->track = t;
    read_order_ = 0;
    for (const auto& e : events_) {
        const std::string chunk = std::format("{},{}", read_order_++, e.fields);
        ass_process_chunk(t, chunk.data(), int(chunk.size()), e.start_ms, e.end_ms - e.start_ms);
    }
}

void Renderer::add(std::vector<TextEvent> text, std::vector<BitmapEvent> bitmaps)
{
    if (!has_track_) return;
    for (auto& e : text) {
        if (!seen_.emplace(e.start_ms, e.end_ms, e.fields).second) continue;
        if (ass_->track) {
            const std::string chunk = std::format("{},{}", read_order_++, e.fields);
            ass_process_chunk(ass_->track, chunk.data(), int(chunk.size()), e.start_ms, e.end_ms - e.start_ms);
        }
        events_.push_back(std::move(e));
    }
    bool added = false;
    for (auto& b : bitmaps) {
        auto at = std::lower_bound(bitmaps_.begin(), bitmaps_.end(), b.start_ms,
                                   [](const BitmapEvent& x, int64_t s) { return x.start_ms < s; });
        if (at != bitmaps_.end() && at->start_ms == b.start_ms) continue;  // seen (after a seek)
        bitmaps_.insert(at, std::move(b));
        added = true;
    }
    if (added)
        for (auto& v : views_) v.bitmap_index = -2;
}

void Renderer::set_style(const SubtitleStyle& s)
{
    const bool header_change = s.font != style_.font || s.size != style_.size || s.bold != style_.bold ||
                               s.colour != style_.colour || s.outline_colour != style_.outline_colour ||
                               s.outline != style_.outline || s.shadow != style_.shadow ||
                               s.shadow_colour != style_.shadow_colour || s.background != style_.background ||
                               s.background_colour != style_.background_colour || s.position != style_.position;
    const bool rest = !(s == style_);
    style_ = s;
    if (header_change && has_track_ && !format_.bitmap && !(format_.ass && !format_.header.empty())) rebuild_track();
    if (rest)
        for (auto& v : views_) v.dirty = true, v.bitmap_index = -2;
}

const Image& Renderer::render(View view, double t, pipeline::Size frame, pipeline::Rect video)
{
    ViewState& v = views_[view];
    const bool moved = !(frame == v.frame) || video.x != v.video.x || video.y != v.video.y || video.w != v.video.w || video.h != v.video.h;
    if (moved) v.dirty = true, v.bitmap_index = -2;
    v.frame = frame;
    v.video = video;
    bool changed = false;
    if (!has_track_ || !style_.visible || !frame.w || !frame.h || !video.w || !video.h) {
        if (!v.image.empty()) v.image = {}, v.image.version = ++versions_;
        v.bitmap_index = -2;
        return v.image;
    }
    const int64_t ms = std::llround((t - style_.delay_s) * 1000);
    if (format_.bitmap) render_bitmap(view, ms, frame, video, changed);
    else render_text(view, ms, frame, video, changed);
    if (changed) v.image.version = ++versions_;
    v.dirty = false;
    return v.image;
}

void Renderer::render_text(View view, int64_t ms, pipeline::Size frame, pipeline::Rect video, bool& changed)
{
    ViewState& v = views_[view];
    ASS_Renderer* r = ass_->r[view];
    if (!r || !ass_->track) {
        if (!v.image.empty()) v.image = {}, changed = true;
        return;
    }
    if (v.dirty) {
        ass_set_frame_size(r, int(frame.w), int(frame.h));
        ass_set_storage_size(r, video_w_, video_h_);
        const int top = video.y, left = video.x;
        const int bottom = int(frame.h) - video.y - int(video.h), right = int(frame.w) - video.x - int(video.w);
        ass_set_margins(r, top, bottom, left, right);
        ass_set_use_margins(r, style_.use_black_bars);
        const bool file_styles = format_.ass && !format_.header.empty();
        if (file_styles && style_.own_style_for_ass) {
            // The file's dialogue in this style (positioned signs and typesetting keep theirs). libass reads the
            // override in units of a 288-line script.
            const double k = 288.0 / 1080.0;
            ass_->override_font = style_.font.empty() ? "sans-serif" : style_.font;
            ASS_Style st{};
            st.Name = const_cast<char*>("Nitid");
            st.FontName = ass_->override_font.data();
            st.FontSize = style_.size * k;
            st.PrimaryColour = libass_colour(style_.colour);
            st.SecondaryColour = 0x0000FF00u;
            st.OutlineColour = libass_colour(style_.background ? style_.background_colour : style_.outline_colour);
            st.BackColour = libass_colour(style_.shadow_colour);
            st.Bold = style_.bold;
            st.ScaleX = st.ScaleY = 1.0;
            st.BorderStyle = style_.background ? 3 : 1;
            st.Outline = (style_.background ? std::max(2.0, style_.size * 0.12) : style_.outline) * k;
            st.Shadow = style_.background ? 0 : style_.shadow * k;
            st.Alignment = 2;
            st.MarginL = st.MarginR = int(std::lround(1920 / 25.0 * k));
            st.MarginV = int(std::lround(style_.position * 1080 / 100 * k));
            st.Encoding = 1;
            ass_set_selective_style_override(r, &st);
            ass_set_selective_style_override_enabled(r, ASS_OVERRIDE_BIT_STYLE | ASS_OVERRIDE_BIT_SELECTIVE_FONT_SCALE);
            ass_set_font_scale(r, 1.0);
            ass_set_line_position(r, 0);
        } else if (file_styles) {
            // The file's own look; the size and height settings scale and lift its dialogue.
            ass_set_selective_style_override_enabled(r, ASS_OVERRIDE_BIT_SELECTIVE_FONT_SCALE);
            ass_set_font_scale(r, style_.size / kDefaultSize);
            ass_set_line_position(r, std::clamp(style_.position - kDefaultPosition, 0.0, 100.0));
        } else {
            ass_set_selective_style_override_enabled(r, ASS_OVERRIDE_DEFAULT);
            ass_set_font_scale(r, 1.0);
            ass_set_line_position(r, 0);
        }
    }
    int detect = 0;
    ASS_Image* img = ass_render_frame(r, ass_->track, ms, &detect);
    if (detect == 0 && !v.dirty) return;
    changed = true;
    // Bounding box of everything visible.
    int x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    for (ASS_Image* i = img; i; i = i->next) {
        if (i->w <= 0 || i->h <= 0 || (i->color & 255) == 255) continue;
        x0 = std::min(x0, i->dst_x), y0 = std::min(y0, i->dst_y);
        x1 = std::max(x1, i->dst_x + i->w), y1 = std::max(y1, i->dst_y + i->h);
    }
    x0 = std::max(x0, 0), y0 = std::max(y0, 0), x1 = std::min(x1, int(frame.w)), y1 = std::min(y1, int(frame.h));
    if (x1 <= x0 || y1 <= y0) {
        v.image.w = v.image.h = 0;
        v.image.rgba.clear();
        return;
    }
    Image& out = v.image;
    out.x = x0, out.y = y0, out.w = x1 - x0, out.h = y1 - y0;
    out.rgba.assign(size_t(out.w) * out.h * 4, 0);
    for (ASS_Image* i = img; i; i = i->next) {
        const uint32_t c = i->color;
        const uint32_t opacity = 255 - (c & 255);
        if (i->w <= 0 || i->h <= 0 || opacity == 0) continue;
        const uint32_t cr = c >> 24, cg = (c >> 16) & 255, cb = (c >> 8) & 255;
        for (int y = std::max(i->dst_y, y0); y < std::min(i->dst_y + i->h, y1); ++y) {
            const uint8_t* src = i->bitmap + size_t(y - i->dst_y) * i->stride;
            uint8_t* dst = &out.rgba[(size_t(y - y0) * out.w) * 4];
            for (int x = std::max(i->dst_x, x0); x < std::min(i->dst_x + i->w, x1); ++x) {
                const uint32_t cov = src[x - i->dst_x];
                if (!cov) continue;
                const uint32_t a = (cov * opacity + 127) / 255;
                blend(dst + size_t(x - x0) * 4, (cr * a + 127) / 255, (cg * a + 127) / 255, (cb * a + 127) / 255, a);
            }
        }
    }
}

void Renderer::render_bitmap(View view, int64_t ms, pipeline::Size frame, pipeline::Rect video, bool& changed)
{
    ViewState& v = views_[view];
    // The event on screen: the last one started; it ends at its end time or when the next one starts.
    auto it = std::upper_bound(bitmaps_.begin(), bitmaps_.end(), ms, [](int64_t t, const BitmapEvent& e) { return t < e.start_ms; });
    int index = -1;
    if (it != bitmaps_.begin()) {
        const BitmapEvent& e = *std::prev(it);
        if (!e.rects.empty() && (e.end_ms < 0 || ms < e.end_ms)) index = int(std::prev(it) - bitmaps_.begin());
    }
    if (index == v.bitmap_index && !v.dirty) return;
    v.bitmap_index = index;
    changed = true;
    Image& out = v.image;
    out.w = out.h = 0;
    out.rgba.clear();
    if (index < 0) return;
    const BitmapEvent& e = bitmaps_[size_t(index)];
    const double cw = format_.canvas_w > 0 ? format_.canvas_w : video_w_, ch = format_.canvas_h > 0 ? format_.canvas_h : video_h_;
    if (cw <= 0 || ch <= 0) return;
    // Canvas -> frame: onto the video, scaled by the size setting around the bottom centre, lifted by the height one.
    const double sx = video.w / cw, sy = video.h / ch, k = style_.size / kDefaultSize;
    const double lift = (style_.position - kDefaultPosition) / 100 * video.h;
    auto fx = [&](double cx) { return video.x + ((cx - cw / 2) * k + cw / 2) * sx; };
    auto fy = [&](double cy) { return video.y + ((cy - ch) * k + ch) * sy - lift; };
    int x0 = INT32_MAX, y0 = INT32_MAX, x1 = INT32_MIN, y1 = INT32_MIN;
    for (const auto& r : e.rects) {
        x0 = std::min(x0, int(std::floor(fx(r.x)))), y0 = std::min(y0, int(std::floor(fy(r.y))));
        x1 = std::max(x1, int(std::ceil(fx(r.x + r.w)))), y1 = std::max(y1, int(std::ceil(fy(r.y + r.h))));
    }
    x0 = std::max(x0, 0), y0 = std::max(y0, 0), x1 = std::min(x1, int(frame.w)), y1 = std::min(y1, int(frame.h));
    if (x1 <= x0 || y1 <= y0) return;
    out.x = x0, out.y = y0, out.w = x1 - x0, out.h = y1 - y0;
    out.rgba.assign(size_t(out.w) * out.h * 4, 0);
    const double scale_x = sx * k, scale_y = sy * k;
    for (const auto& r : e.rects) {
        const int dx0 = std::max(x0, int(std::floor(fx(r.x)))), dx1 = std::min(x1, int(std::ceil(fx(r.x + r.w))));
        const int dy0 = std::max(y0, int(std::floor(fy(r.y)))), dy1 = std::min(y1, int(std::ceil(fy(r.y + r.h))));
        for (int y = dy0; y < dy1; ++y) {
            // Bilinear sample of the rectangle at the pixel centre.
            const double sy_ = (y + 0.5 - fy(r.y)) / scale_y - 0.5;
            const int iy = int(std::floor(sy_));
            const double wy = sy_ - iy;
            for (int x = dx0; x < dx1; ++x) {
                const double sx_ = (x + 0.5 - fx(r.x)) / scale_x - 0.5;
                const int ix = int(std::floor(sx_));
                const double wx = sx_ - ix;
                double acc[4] = {0, 0, 0, 0};
                for (int j = 0; j < 2; ++j)
                    for (int i = 0; i < 2; ++i) {
                        const int px = ix + i, py = iy + j;
                        if (px < 0 || py < 0 || px >= r.w || py >= r.h) continue;
                        const double w = (i ? wx : 1 - wx) * (j ? wy : 1 - wy);
                        const uint8_t* p = &r.rgba[(size_t(py) * r.w + px) * 4];
                        for (int c = 0; c < 4; ++c) acc[c] += p[c] * w;
                    }
                if (acc[3] < 0.5) continue;
                blend(&out.rgba[(size_t(y - y0) * out.w + (x - x0)) * 4], uint32_t(acc[0] + 0.5), uint32_t(acc[1] + 0.5),
                      uint32_t(acc[2] + 0.5), std::min(255u, uint32_t(acc[3] + 0.5)));
            }
        }
    }
}

} // namespace nitid::subs
