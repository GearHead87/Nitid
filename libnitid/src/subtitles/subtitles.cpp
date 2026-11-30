// Public subtitle helpers: track labels, language names, the style file (subtitles.conf), fonts.
#include <nitid/subtitles.hpp>

#include <fontconfig/fontconfig.h>

#include <algorithm>
#include <cctype>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <system_error>
#include <utility>

namespace nitid {

namespace fs = std::filesystem;

namespace {

std::string lower(std::string s)
{
    std::transform(s.begin(), s.end(), s.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return s;
}

std::string trim(std::string s)
{
    const auto a = s.find_first_not_of(" \t\r\n"), b = s.find_last_not_of(" \t\r\n");
    return a == std::string::npos ? std::string() : s.substr(a, b - a + 1);
}

// ISO 639-1, 639-2/B and 639-2/T codes of the common languages.
struct Lang {
    const char* name;
    const char* codes[3];
};
const Lang kLangs[] = {
    {"English", {"en", "eng", nullptr}},       {"Bengali", {"bn", "ben", nullptr}},     {"Hindi", {"hi", "hin", nullptr}},
    {"Urdu", {"ur", "urd", nullptr}},          {"Arabic", {"ar", "ara", nullptr}},      {"Spanish", {"es", "spa", nullptr}},
    {"French", {"fr", "fre", "fra"}},          {"German", {"de", "ger", "deu"}},        {"Italian", {"it", "ita", nullptr}},
    {"Portuguese", {"pt", "por", nullptr}},    {"Russian", {"ru", "rus", nullptr}},     {"Japanese", {"ja", "jpn", nullptr}},
    {"Korean", {"ko", "kor", nullptr}},        {"Chinese", {"zh", "chi", "zho"}},       {"Turkish", {"tr", "tur", nullptr}},
    {"Dutch", {"nl", "dut", "nld"}},           {"Polish", {"pl", "pol", nullptr}},      {"Swedish", {"sv", "swe", nullptr}},
    {"Norwegian", {"no", "nor", "nob"}},       {"Danish", {"da", "dan", nullptr}},      {"Finnish", {"fi", "fin", nullptr}},
    {"Greek", {"el", "gre", "ell"}},           {"Hebrew", {"he", "heb", nullptr}},      {"Persian", {"fa", "per", "fas"}},
    {"Indonesian", {"id", "ind", nullptr}},    {"Malay", {"ms", "may", "msa"}},         {"Thai", {"th", "tha", nullptr}},
    {"Vietnamese", {"vi", "vie", nullptr}},    {"Ukrainian", {"uk", "ukr", nullptr}},   {"Czech", {"cs", "cze", "ces"}},
    {"Hungarian", {"hu", "hun", nullptr}},     {"Romanian", {"ro", "rum", "ron"}},      {"Tamil", {"ta", "tam", nullptr}},
    {"Telugu", {"te", "tel", nullptr}},        {"Croatian", {"hr", "hrv", nullptr}},    {"Serbian", {"sr", "srp", nullptr}},
    {"Bulgarian", {"bg", "bul", nullptr}},     {"Slovak", {"sk", "slo", "slk"}},        {"Filipino", {"tl", "fil", "tgl"}},
};

const Lang* find_lang(const std::string& code)
{
    std::string c = lower(trim(code));
    c = c.substr(0, c.find_first_of("-_"));  // "en-US" -> "en"
    for (const auto& l : kLangs) {
        if (lower(l.name) == c) return &l;
        for (const char* k : l.codes)
            if (k && c == k) return &l;
    }
    return nullptr;
}

std::string codec_label(const std::string& codec)
{
    if (codec == "subrip" || codec == "srt") return "SRT";
    if (codec == "ass" || codec == "ssa") return "ASS";
    if (codec == "webvtt") return "WebVTT";
    if (codec == "mov_text") return "Text";
    if (codec == "hdmv_pgs_subtitle") return "PGS";
    if (codec == "dvd_subtitle") return "VobSub";
    if (codec == "dvb_subtitle") return "DVB";
    if (codec == "microdvd") return "MicroDVD";
    std::string u = codec;
    std::transform(u.begin(), u.end(), u.begin(), [](unsigned char c) { return char(std::toupper(c)); });
    return u;
}

std::string hex(uint32_t c) { return std::format("{:08X}", c); }

bool parse_hex(const std::string& v, uint32_t& out)
{
    std::string s = trim(v);
    if (!s.empty() && s[0] == '#') s = s.substr(1);
    if (s.size() == 6) s += "FF";
    if (s.size() != 8 || s.find_first_not_of("0123456789abcdefABCDEF") != std::string::npos) return false;
    out = uint32_t(std::stoul(s, nullptr, 16));
    return true;
}

} // namespace

std::string language_name(const std::string& code)
{
    if (const Lang* l = find_lang(code)) return l->name;
    return code;
}

bool language_matches(const std::string& track_language, const std::string& wanted)
{
    if (track_language.empty() || wanted.empty()) return false;
    const Lang* a = find_lang(track_language);
    const Lang* b = find_lang(wanted);
    if (a && b) return a == b;
    return lower(trim(track_language)) == lower(trim(wanted));
}

std::string subtitle_track_label(const SubtitleTrack& t)
{
    std::vector<std::string> parts;
    if (t.external) {
        parts.push_back(t.title);
    } else {
        parts.push_back(t.language.empty() ? std::format("Track {}", t.id) : language_name(t.language));
        const std::string codec = codec_label(t.codec);
        if (!t.title.empty() && lower(t.title) != lower(parts[0]) && lower(t.title) != lower(codec)) parts.push_back(t.title);
        parts.push_back(codec);
    }
    if (t.forced) parts.push_back("forced");
    std::string s;
    for (const auto& p : parts) s += (s.empty() ? "" : " · ") + p;
    return s;
}

std::string format_subtitle_style(const SubtitleStyle& s, const std::vector<std::string>& languages)
{
    std::string langs;
    for (const auto& l : languages) langs += (langs.empty() ? "" : ", ") + l;
    std::ostringstream o;
    o << "# Nitid subtitles: how they look and which languages to pick (nitid and nitid-qt write this file)\n"
      << "languages = " << langs << "\n"
      << "visible = " << (s.visible ? "yes" : "no") << "\n"
      << std::format("delay_ms = {:.0f}\n", s.delay_s * 1000) << "font = " << s.font << "\n"
      << std::format("size = {:g}\n", s.size) << "bold = " << (s.bold ? "yes" : "no") << "\n"
      << "colour = " << hex(s.colour) << "\n"
      << "outline_colour = " << hex(s.outline_colour) << "\n"
      << std::format("outline = {:g}\n", s.outline) << std::format("shadow = {:g}\n", s.shadow)
      << "shadow_colour = " << hex(s.shadow_colour) << "\n"
      << "background = " << (s.background ? "yes" : "no") << "\n"
      << "background_colour = " << hex(s.background_colour) << "\n"
      << std::format("position = {:g}\n", s.position) << "use_black_bars = " << (s.use_black_bars ? "yes" : "no") << "\n"
      << "own_style_for_ass = " << (s.own_style_for_ass ? "yes" : "no") << "\n"
      << "encoding = " << s.encoding << "\n"
      << "burn_in = " << (s.burn_in ? "yes" : "no") << "\n";
    return o.str();
}

void parse_subtitle_style(const std::string& text, SubtitleStyle& s, std::vector<std::string>& languages)
{
    std::istringstream in(text);
    for (std::string line; std::getline(in, line);) {
        line = trim(line);
        if (line.empty() || line[0] == '#') continue;
        const auto eq = line.find('=');
        if (eq == std::string::npos) continue;
        const std::string k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        auto flag = [&](bool& b) { b = v == "yes" || v == "true" || v == "1" || v == "on"; };
        auto num = [&](double& d, double lo, double hi) {
            try {
                d = std::clamp(std::stod(v), lo, hi);
            } catch (...) {
            }
        };
        if (k == "languages") {
            languages.clear();
            std::istringstream ls(v);
            for (std::string l; std::getline(ls, l, ',');)
                if (!trim(l).empty()) languages.push_back(trim(l));
        } else if (k == "visible") flag(s.visible);
        else if (k == "delay_ms") {
            double ms = s.delay_s * 1000;
            num(ms, -600000, 600000);
            s.delay_s = ms / 1000;
        } else if (k == "font" && !v.empty()) s.font = v;
        else if (k == "size") num(s.size, 8, 200);
        else if (k == "bold") flag(s.bold);
        else if (k == "colour") parse_hex(v, s.colour);
        else if (k == "outline_colour") parse_hex(v, s.outline_colour);
        else if (k == "outline") num(s.outline, 0, 20);
        else if (k == "shadow") num(s.shadow, 0, 20);
        else if (k == "shadow_colour") parse_hex(v, s.shadow_colour);
        else if (k == "background") flag(s.background);
        else if (k == "background_colour") parse_hex(v, s.background_colour);
        else if (k == "position") num(s.position, 0, 90);
        else if (k == "use_black_bars") flag(s.use_black_bars);
        else if (k == "own_style_for_ass") flag(s.own_style_for_ass);
        else if (k == "encoding" && !v.empty()) s.encoding = v;
        else if (k == "burn_in") flag(s.burn_in);
    }
}

std::string subtitle_style_path()
{
    fs::path base;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = fs::path(h) / ".config";
    else return {};
    return (base / "nitid" / "subtitles.conf").string();
}

void load_subtitle_style(SubtitleStyle& s, std::vector<std::string>& languages)
{
    const std::string path = subtitle_style_path();
    if (path.empty()) return;
    std::ifstream f(path);
    if (!f) return;
    std::stringstream ss;
    ss << f.rdbuf();
    parse_subtitle_style(ss.str(), s, languages);
}

bool save_subtitle_style(const SubtitleStyle& s, const std::vector<std::string>& languages, std::string* error)
{
    const std::string path = subtitle_style_path();
    if (path.empty()) {
        if (error) *error = "no home folder (set XDG_CONFIG_HOME or HOME)";
        return false;
    }
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    const std::string tmp = path + ".tmp";
    {
        std::ofstream f(tmp, std::ios::trunc);
        f << format_subtitle_style(s, languages);
        if (!f) {
            if (error) *error = "can't write " + tmp;
            return false;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) {
        if (error) *error = "can't write " + path + ": " + ec.message();
        return false;
    }
    return true;
}

const std::vector<std::string>& subtitle_encodings()
{
    static const std::vector<std::string> list = {
        "auto",         "UTF-8",        "WINDOWS-1252", "WINDOWS-1250", "WINDOWS-1251", "WINDOWS-1253", "WINDOWS-1254",
        "WINDOWS-1255", "WINDOWS-1256", "WINDOWS-1257", "ISO-8859-1",   "ISO-8859-2",   "ISO-8859-5",   "ISO-8859-7",
        "ISO-8859-9",   "KOI8-R",       "SHIFT_JIS",    "EUC-JP",       "GB18030",      "BIG5",         "EUC-KR",
        "TIS-620",      "CP1258",
    };
    return list;
}

std::vector<std::string> font_families()
{
    std::vector<std::string> out;
    if (!FcInit()) return out;
    FcPattern* pat = FcPatternCreate();
    FcObjectSet* os = FcObjectSetBuild(FC_FAMILY, nullptr);
    FcFontSet* fs = FcFontList(nullptr, pat, os);
    if (fs) {
        for (int i = 0; i < fs->nfont; ++i) {
            FcChar8* fam = nullptr;
            if (FcPatternGetString(fs->fonts[i], FC_FAMILY, 0, &fam) == FcResultMatch && fam) out.emplace_back(reinterpret_cast<char*>(fam));
        }
        FcFontSetDestroy(fs);
    }
    FcObjectSetDestroy(os);
    FcPatternDestroy(pat);
    std::sort(out.begin(), out.end(), [](const std::string& a, const std::string& b) { return lower(a) < lower(b); });
    out.erase(std::unique(out.begin(), out.end()), out.end());
    out.insert(out.begin(), "sans-serif");
    return out;
}

} // namespace nitid
