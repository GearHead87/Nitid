#pragma once

#include <nitid/export.hpp>

#include <cstdint>
#include <string>
#include <vector>

namespace nitid {

// What the engine knows about the open input.
struct SourceInfo {
    std::string name;         // file name (or device name for live inputs, later)
    std::string codec;        // e.g. "h264", "hevc", "av1"
    std::string decoder;      // e.g. "NVDEC (cuda)" or "software"
    std::uint32_t width = 0;
    std::uint32_t height = 0;
    double fps = 0;           // frame rate the engine plays at (after source_step)
    double duration_s = 0;    // 0 if unknown
    std::string audio;        // e.g. "aac 48000 Hz 2 ch -> PipeWire 1.6.11", or why there is no sound
    bool has_audio = false;   // sound is playing (window output only)
    bool live = false;        // screen capture / PipeWire: no duration, no seeking
};

struct OpenOptions {
    // Use only every Nth decoded frame (fps / N). Used by tests: drop frames, let frame generation
    // rebuild them, compare with the real ones.
    int source_step = 1;
    bool loop = false;        // start again at the end instead of stopping
    bool hw_decode = true;    // try NVDEC first, fall back to software decoding
    bool audio = true;        // play the sound (window output only; headless output never plays sound)
    int audio_track = -1;     // the sound track to play and record (AudioTrack::id); -1: the file's default (0.13)
};

// One of a file's sound tracks (0.13): languages, commentary, stereo / surround versions.
struct AudioTrack {
    int id = -1;              // for Engine::select_audio_track() (the stream's number in the file)
    std::string language;     // ISO 639 code from the file ("eng", "jpn"), or ""
    std::string title;        // the track's title ("Commentary", "Stereo"), or ""
    std::string codec;        // "aac", "ac3", "eac3", "dts", "truehd", "opus", "flac", ...
    int channels = 0;
    int sample_rate = 0;
    bool is_default = false;  // the file marks it as the default track
};
// A track's name for menus: "English · AC-3 5.1", "Japanese · Commentary · AAC stereo", "Track 2 · Opus stereo".
NITID_EXPORT std::string audio_track_label(const AudioTrack& t);

// A chapter of a file (0.13), in the video's time (the same as Engine::position()).
struct Chapter {
    double start_s = 0;
    double end_s = 0;
    std::string title;        // from the file, or "" (then "Chapter N" in menus)
};
// The chapter `position_s` is in (index into `chapters`), or -1 before the first one.
NITID_EXPORT int chapter_at(const std::vector<Chapter>& chapters, double position_s);
// "Chapter 3: The Heist" (index from 0; the title, or just "Chapter 3").
NITID_EXPORT std::string chapter_label(const std::vector<Chapter>& chapters, int index);

// Screen capture through the desktop's portal (it asks the user which screen or window to share).
struct ScreenCaptureOptions {
    bool monitors = true;   // offer whole screens
    bool windows = true;    // offer single windows
    bool cursor = true;     // include the mouse pointer
    bool remember = false;  // true: the desktop remembers the choice, so there is no dialog next time (restore token,
                            // kept in $XDG_STATE_HOME/nitid/screencast-token). Off by default (0.7+): the dialog
                            // always asks, so another screen or window can be picked; an old token is deleted.
};

} // namespace nitid
