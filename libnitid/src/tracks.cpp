// Labels for audio tracks and chapters (0.13); the tracks themselves come from the file (input/ffmpeg_file_source).
#include <nitid/source.hpp>
#include <nitid/subtitles.hpp>

#include <algorithm>
#include <cctype>
#include <format>
#include <vector>

namespace nitid {

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string codec_label(const std::string& codec)
{
    if (codec == "aac") return "AAC";
    if (codec == "ac3") return "AC-3";
    if (codec == "eac3") return "E-AC-3";
    if (codec == "dts") return "DTS";
    if (codec == "truehd") return "TrueHD";
    if (codec == "opus") return "Opus";
    if (codec == "vorbis") return "Vorbis";
    if (codec == "flac") return "FLAC";
    if (codec == "mp3" || codec == "mp3float") return "MP3";
    if (codec == "mp2") return "MP2";
    if (codec.starts_with("pcm_")) return "PCM";
    std::string u = codec;
    std::transform(u.begin(), u.end(), u.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    return u;
}

std::string channels_label(int n)
{
    switch (n) {
        case 0: return "";
        case 1: return "mono";
        case 2: return "stereo";
        case 6: return "5.1";
        case 8: return "7.1";
        default: return std::format("{} ch", n);
    }
}

} // namespace

std::string audio_track_label(const AudioTrack& t)
{
    std::vector<std::string> parts;
    parts.push_back(t.language.empty() ? std::format("Track {}", t.id) : language_name(t.language));
    std::string format = codec_label(t.codec);
    if (const std::string ch = channels_label(t.channels); !ch.empty()) format += " " + ch;
    if (!t.title.empty() && lower(t.title) != lower(parts[0]) && lower(t.title) != lower(format)) parts.push_back(t.title);
    parts.push_back(format);
    std::string s;
    for (const auto& p : parts) s += (s.empty() ? "" : " · ") + p;
    return s;
}

int chapter_at(const std::vector<Chapter>& chapters, double position_s)
{
    int found = -1;
    // A small tolerance: a seek to a chapter's start can land a frame before it.
    for (size_t i = 0; i < chapters.size(); ++i)
        if (chapters[i].start_s <= position_s + 0.05) found = int(i);
    return found;
}

std::string chapter_label(const std::vector<Chapter>& chapters, int index)
{
    if (index < 0 || index >= int(chapters.size())) return "";
    const std::string& title = chapters[size_t(index)].title;
    const std::string n = std::format("Chapter {}", index + 1);
    // Files often name chapters "Chapter 03" or "Chapter 3" already: no "Chapter 3: Chapter 03".
    if (title.empty() || lower(title).starts_with("chapter")) return title.empty() ? n : title;
    return n + ": " + title;
}

} // namespace nitid
