#pragma once

// Subtitles (0.11): the file's own tracks and external files (SRT, ASS/SSA, WebVTT, MicroDVD, PGS .sup, VobSub
// .idx), drawn with libass at the output's resolution after upscaling and frame generation.
#include <nitid/export.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace nitid {

struct SubtitleTrack {
    int id = -1;               // for Engine::select_subtitle()
    std::string language;      // ISO 639 code from the file ("eng", "ben") or the file name ("en"), or ""
    std::string title;         // the track's title ("SDH", "Signs & Songs"), or the file name for external files
    std::string codec;         // "subrip", "ass", "webvtt", "mov_text", "hdmv_pgs_subtitle", "dvd_subtitle", ...
    bool bitmap = false;       // picture subtitles (PGS, VobSub, DVB): only size and position apply
    bool is_default = false;   // the file marks it as the default track
    bool forced = false;       // forced subtitles (only the lines in another language)
    bool external = false;     // loaded from a separate file
    std::string path;          // external: the file
};

// A track's name for menus: "English · SDH · SRT", "Japanese · ASS · forced", "Movie.en.srt".
NITID_EXPORT std::string subtitle_track_label(const SubtitleTrack& t);
// "eng" / "en" -> "English" (the common languages; anything else is returned as given).
NITID_EXPORT std::string language_name(const std::string& code);
// Whether a track's language matches a wanted one ("en" matches "eng" and "en-US"; case-insensitive).
NITID_EXPORT bool language_matches(const std::string& track_language, const std::string& wanted);

// How subtitles look. Sizes are pixels on a picture 1080 pixels tall (they scale with the picture).
struct SubtitleStyle {
    bool visible = true;
    double delay_s = 0;              // + = the subtitles come later
    std::string font = "sans-serif"; // a font family (fontconfig)
    double size = 52;                // text height
    bool bold = false;
    std::uint32_t colour = 0xFFFFFFFF;          // RRGGBBAA (AA: FF = opaque)
    std::uint32_t outline_colour = 0x000000FF;
    double outline = 3;              // outline thickness
    double shadow = 1;               // shadow distance (0 = none)
    std::uint32_t shadow_colour = 0x00000080;
    bool background = false;         // a box behind the text (instead of the outline)
    std::uint32_t background_colour = 0x000000A0;
    double position = 4;             // the lowest line's distance from the bottom, % of the picture height
    bool use_black_bars = false;     // the text may sit in black bars around the picture
    bool own_style_for_ass = false;  // ASS / SSA files: use this style instead of the file's own
    std::string encoding = "auto";   // external text files: "auto" (UTF-8 / UTF-16, else Windows-1252) or an iconv
                                     // name ("WINDOWS-1256", "ISO-8859-2", "SHIFT_JIS", ...)
    bool burn_in = false;            // also in recordings and the virtual camera (export: always when a track is on)

    bool operator==(const SubtitleStyle&) const = default;
};

// The style as text (key = value lines) and back; unknown keys are ignored. Also holds the preferred languages
// (comma-separated "en, bn"), which the apps use to pick a track.
NITID_EXPORT std::string format_subtitle_style(const SubtitleStyle& s, const std::vector<std::string>& languages);
NITID_EXPORT void parse_subtitle_style(const std::string& text, SubtitleStyle& s, std::vector<std::string>& languages);
// $XDG_CONFIG_HOME/nitid/subtitles.conf (~/.config/...): load (defaults if missing) and save.
NITID_EXPORT std::string subtitle_style_path();
NITID_EXPORT void load_subtitle_style(SubtitleStyle& s, std::vector<std::string>& languages);
NITID_EXPORT bool save_subtitle_style(const SubtitleStyle& s, const std::vector<std::string>& languages, std::string* error = nullptr);

// Encodings offered for external text files (the first is "auto").
NITID_EXPORT const std::vector<std::string>& subtitle_encodings();
// Font families installed on this machine (fontconfig), sorted; empty if fontconfig isn't available.
NITID_EXPORT std::vector<std::string> font_families();

} // namespace nitid
