#include <nitid/settings.hpp>

#include <algorithm>
#include <charconv>
#include <cmath>
#include <cstdio>
#include <utility>
#include <vector>

namespace nitid {

std::string_view to_string(Upscaler u) noexcept
{
    switch (u) {
        case Upscaler::Off: return "off";
        case Upscaler::VfxSuperRes: return "VFX VSR";
        case Upscaler::Fsr1: return "FSR 1";
        case Upscaler::Nis: return "NIS";
        case Upscaler::Dlss: return "DLSS";
    }
    return "?";
}

std::string_view to_string(SuperResQuality q) noexcept
{
    switch (q) {
        case SuperResQuality::Bicubic: return "bicubic";
        case SuperResQuality::Low: return "low";
        case SuperResQuality::Medium: return "medium";
        case SuperResQuality::High: return "high";
        case SuperResQuality::Ultra: return "ultra";
    }
    return "?";
}

std::string_view to_string(FrameGen f) noexcept
{
    switch (f) {
        case FrameGen::Off: return "off";
        case FrameGen::VfxFrameGen: return "VFX frame gen";
        case FrameGen::DlssFrameGen: return "DLSS frame gen";
    }
    return "?";
}

std::string_view to_string(Cleanup c) noexcept
{
    switch (c) {
        case Cleanup::Off: return "off";
        case Cleanup::Denoise: return "denoise";
        case Cleanup::Deblur: return "deblur";
    }
    return "?";
}

std::string_view to_string(LiveMode m) noexcept
{
    switch (m) {
        case LiveMode::LowLatency: return "low latency";
        case LiveMode::Smooth: return "smooth";
    }
    return "?";
}

std::string_view to_string(FrameGenQuality q) noexcept
{
    switch (q) {
        case FrameGenQuality::Low: return "low";
        case FrameGenQuality::Medium: return "medium";
        case FrameGenQuality::High: return "high";
    }
    return "?";
}

std::string_view to_string(DlssPreset p) noexcept
{
    switch (p) {
        case DlssPreset::Auto: return "auto";
        case DlssPreset::J: return "J";
        case DlssPreset::K: return "K";
        case DlssPreset::L: return "L";
        case DlssPreset::M: return "M";
    }
    return "?";
}

std::string_view to_string(DlssFrameGenMode m) noexcept
{
    switch (m) {
        case DlssFrameGenMode::Full: return "full";
        case DlssFrameGenMode::Lite: return "lite";
    }
    return "?";
}

std::string_view to_string(Enhance e) noexcept
{
    switch (e) {
        case Enhance::Off: return "off";
        case Enhance::Dlss5: return "DLSS 5";
    }
    return "?";
}

std::string_view to_string(Dlss5Style st) noexcept
{
    switch (st) {
        case Dlss5Style::Default: return "default";
        case Dlss5Style::Natural: return "natural";
        case Dlss5Style::Cinematic: return "cinematic";
    }
    return "?";
}

std::string_view to_string(Dlss5Placement p) noexcept
{
    switch (p) {
        case Dlss5Placement::Auto: return "auto";
        case Dlss5Placement::BeforeUpscale: return "before upscaling";
        case Dlss5Placement::AfterUpscale: return "after upscaling";
    }
    return "?";
}

bool Dlss5Layer::tuned() const
{
    Dlss5Layer d;
    d.enabled = enabled, d.style = style, d.intensity = intensity;
    return !(*this == d);
}

int dlss5_active_layers(const Settings& s) noexcept
{
    int n = 0;
    for (int i = 0; i < std::clamp(s.dlss5_layer_count, 1, kMaxDlss5Layers); ++i) n += s.dlss5_layers[size_t(i)].enabled;
    return n;
}

std::string dlss5_layer_name(const Dlss5Layer& l)
{
    std::string n;
    auto add = [&](std::string_view part) { n += (n.empty() ? "" : " ") + std::string(part); };
    if (l.style != Dlss5Style::Default) add(to_string(l.style));
    if (l.intensity < 0.995f) add(std::to_string(int(std::lround(l.intensity * 100))) + "%");
    if (l.tuned()) add("tuned");
    return n.empty() ? "default" : n;
}

std::string enhance_name(const Settings& s)
{
    if (s.enhance == Enhance::Off) return "off";
    std::vector<std::string> parts;
    for (int i = 0; i < std::clamp(s.dlss5_layer_count, 1, kMaxDlss5Layers); ++i)
        if (s.dlss5_layers[size_t(i)].enabled) parts.push_back(dlss5_layer_name(s.dlss5_layers[size_t(i)]));
    if (parts.empty()) return "DLSS 5 (all layers off)";
    if (parts.size() == 1) return parts[0] == "default" ? "DLSS 5" : "DLSS 5 " + parts[0];
    std::string n = "DLSS 5 x" + std::to_string(parts.size()) + " (";
    for (size_t i = 0; i < parts.size(); ++i) n += (i ? " + " : "") + parts[i];
    return n + ")";
}

namespace {

std::string number(float v)
{
    char b[32];
    std::snprintf(b, sizeof b, "%.3g", double(v));
    return b;
}

} // namespace

std::string dlss5_layer_spec(const Dlss5Layer& l)
{
    const Dlss5Layer d;
    std::string out;
    auto add = [&](const std::string& kv) { out += (out.empty() ? "" : ",") + kv; };
    if (!l.enabled) add("off");
    if (l.style != d.style) add("style=" + std::string(to_string(l.style)));
    const std::pair<const char*, float Dlss5Layer::*> nums[] = {
        {"intensity", &Dlss5Layer::intensity}, {"tone", &Dlss5Layer::local_tone}, {"structure", &Dlss5Layer::local_structure},
        {"strength", &Dlss5Layer::strength},   {"light", &Dlss5Layer::light},     {"colour", &Dlss5Layer::colour}};
    for (auto [k, m] : nums)
        if (l.*m != d.*m) add(std::string(k) + "=" + number(l.*m));
    if (l.skin >= 0) add("skin=" + number(l.skin));
    return out.empty() ? "default" : out;
}

std::string adjust_spec(const Adjust& a)
{
    const Adjust d;
    std::string out;
    auto add = [&](const std::string& kv) { out += (out.empty() ? "" : ",") + kv; };
    if (a.anti_alias == AntiAlias::Fxaa) add("aa=fxaa");
    const std::pair<const char*, float Adjust::*> nums[] = {
        {"sharpen", &Adjust::sharpen},       {"brightness", &Adjust::brightness}, {"contrast", &Adjust::contrast},
        {"saturation", &Adjust::saturation}, {"gamma", &Adjust::gamma},           {"temperature", &Adjust::temperature},
        {"lut-strength", &Adjust::lut_strength}};
    for (auto [k, m] : nums)
        if (a.*m != d.*m) add(std::string(k) + "=" + number(a.*m));
    return out.empty() ? "default" : out;
}

bool parse_adjust(std::string_view spec, Adjust& out) noexcept
{
    Adjust a;
    a.lut = out.lut;
    if (spec == "default" || spec.empty()) {
        out = a;
        return true;
    }
    while (!spec.empty()) {
        const size_t comma = spec.find(',');
        std::string_view item = spec.substr(0, comma);
        spec = comma == std::string_view::npos ? std::string_view() : spec.substr(comma + 1);
        const size_t eq = item.find('=');
        if (eq == std::string_view::npos) return false;
        const std::string_view k = item.substr(0, eq), v = item.substr(eq + 1);
        if (k == "aa") {
            if (v == "fxaa") a.anti_alias = AntiAlias::Fxaa;
            else if (v == "off") a.anti_alias = AntiAlias::Off;
            else return false;
            continue;
        }
        float x = 0;
        const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
        if (ec != std::errc() || p != v.data() + v.size() || !std::isfinite(x)) return false;
        struct Key {
            std::string_view name;
            float Adjust::*field;
            float lo, hi;
        };
        static constexpr Key keys[] = {{"sharpen", &Adjust::sharpen, 0, 1},         {"brightness", &Adjust::brightness, -0.5f, 0.5f},
                                       {"contrast", &Adjust::contrast, 0, 2},       {"saturation", &Adjust::saturation, 0, 2},
                                       {"gamma", &Adjust::gamma, 0.2f, 5},          {"temperature", &Adjust::temperature, -1, 1},
                                       {"lut-strength", &Adjust::lut_strength, 0, 1}};
        bool ok = false;
        for (const auto& key : keys)
            if (k == key.name) {
                if (x < key.lo || x > key.hi) return false;
                a.*key.field = x;
                ok = true;
            }
        if (!ok) return false;
    }
    out = a;
    return true;
}

std::string adjust_name(const Adjust& a)
{
    if (!a.active()) return "off";
    std::string n;
    auto add = [&](const std::string& part) { n += (n.empty() ? "" : ", ") + part; };
    if (a.anti_alias == AntiAlias::Fxaa) add("FXAA");
    if (a.sharpen > 0) add("sharpen " + std::to_string(int(std::lround(a.sharpen * 100))) + "%");
    if (a.colour()) add("colour");
    if (!a.lut.empty()) {
        const size_t slash = a.lut.find_last_of('/');
        std::string lut = "LUT " + a.lut.substr(slash == std::string::npos ? 0 : slash + 1);
        if (a.lut_strength < 0.995f) lut += " " + std::to_string(int(std::lround(a.lut_strength * 100))) + "%";
        add(lut);
    }
    return n;
}

bool set_dlss5_layers(const std::vector<std::string>& specs, Settings& s, std::string* error)
{
    if (specs.empty() || specs.size() > size_t(kMaxDlss5Layers)) {
        if (error) *error = "DLSS 5 takes 1 to " + std::to_string(kMaxDlss5Layers) + " layers";
        return false;
    }
    std::array<Dlss5Layer, kMaxDlss5Layers> layers{};
    for (size_t i = 0; i < specs.size(); ++i)
        if (!parse_dlss5_layer(specs[i], layers[i])) {
            if (error)
                *error = "DLSS 5 layer " + std::to_string(i + 1) + ": can't read \"" + specs[i] +
                         "\" (keys: style, intensity, tone, structure, skin, strength, light, colour, on/off)";
            return false;
        }
    s.dlss5_layers = layers;
    s.dlss5_layer_count = int(specs.size());
    s.enhance = Enhance::Dlss5;
    return true;
}

bool parse_dlss5_layer(std::string_view spec, Dlss5Layer& out) noexcept
{
    Dlss5Layer l;
    if (spec == "default" || spec.empty()) {
        out = l;
        return true;
    }
    while (!spec.empty()) {
        const size_t comma = spec.find(',');
        std::string_view item = spec.substr(0, comma);
        spec = comma == std::string_view::npos ? std::string_view() : spec.substr(comma + 1);
        if (item == "on" || item == "off") {
            l.enabled = item == "on";
            continue;
        }
        const size_t eq = item.find('=');
        if (eq == std::string_view::npos) return false;
        const std::string_view k = item.substr(0, eq), v = item.substr(eq + 1);
        if (k == "style") {
            bool ok = false;
            for (auto st : {Dlss5Style::Default, Dlss5Style::Natural, Dlss5Style::Cinematic})
                if (v == to_string(st)) l.style = st, ok = true;
            if (!ok) return false;
            continue;
        }
        if (k == "skin" && v == "auto") {
            l.skin = -1.0f;
            continue;
        }
        float x = 0;
        const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), x);
        if (ec != std::errc() || p != v.data() + v.size() || !std::isfinite(x)) return false;
        struct Key {
            std::string_view name;
            float Dlss5Layer::*field;
            float max;
        };
        static constexpr Key keys[] = {{"intensity", &Dlss5Layer::intensity, 1}, {"tone", &Dlss5Layer::local_tone, 1},
                                       {"structure", &Dlss5Layer::local_structure, 1}, {"skin", &Dlss5Layer::skin, 2},
                                       {"strength", &Dlss5Layer::strength, 2},    {"light", &Dlss5Layer::light, 2},
                                       {"colour", &Dlss5Layer::colour, 2},        {"color", &Dlss5Layer::colour, 2}};
        bool ok = false;
        for (const auto& key : keys)
            if (k == key.name) {
                if (x < 0 || x > key.max) return false;
                l.*key.field = x;
                ok = true;
            }
        if (!ok) return false;
    }
    out = l;
    return true;
}

std::string frame_gen_name(const Settings& s)
{
    switch (s.frame_gen) {
        case FrameGen::Off: return "off";
        case FrameGen::VfxFrameGen: return "VFX " + std::string(to_string(s.frame_gen_quality));
        case FrameGen::DlssFrameGen: return s.dlss_frame_gen_mode == DlssFrameGenMode::Lite ? "DLSS lite" : "DLSS";
    }
    return "?";
}

std::string upscaling_name(const Settings& s)
{
    switch (s.upscaler) {
        case Upscaler::Off: return "off";
        case Upscaler::VfxSuperRes: return "VSR " + std::string(to_string(s.super_res_quality));
        case Upscaler::Fsr1:
        case Upscaler::Nis: return std::string(to_string(s.upscaler));
        case Upscaler::Dlss:
            return s.dlss_preset == DlssPreset::Auto ? "DLSS" : "DLSS preset " + std::string(to_string(s.dlss_preset));
    }
    return "?";
}

bool parse_upscaling(std::string_view name, Settings& s) noexcept
{
    if (name == "off") {
        s.upscaler = Upscaler::Off;
        return true;
    }
    if (name == "fsr") {
        s.upscaler = Upscaler::Fsr1;
        return true;
    }
    if (name == "nis") {
        s.upscaler = Upscaler::Nis;
        return true;
    }
    if (name.starts_with("dlss")) {
        auto rest = name.substr(4);
        DlssPreset p = DlssPreset::Auto;
        if (!rest.empty()) {
            if (rest.size() != 2 || rest[0] != '-') return false;
            const char c = rest[1];
            if (c == 'j') p = DlssPreset::J;
            else if (c == 'k') p = DlssPreset::K;
            else if (c == 'l') p = DlssPreset::L;
            else if (c == 'm') p = DlssPreset::M;
            else return false;
        }
        s.upscaler = Upscaler::Dlss;
        s.dlss_preset = p;
        return true;
    }
    for (auto q : {SuperResQuality::Bicubic, SuperResQuality::Low, SuperResQuality::Medium, SuperResQuality::High,
                   SuperResQuality::Ultra})
        if (name == to_string(q)) {
            s.upscaler = Upscaler::VfxSuperRes;
            s.super_res_quality = q;
            return true;
        }
    return false;
}

bool parse_frame_gen(std::string_view name, Settings& s) noexcept
{
    if (name == "off") {
        s.frame_gen = FrameGen::Off;
        return true;
    }
    if (name == "dlss" || name == "dlss-lite") {
        s.frame_gen = FrameGen::DlssFrameGen;
        s.dlss_frame_gen_mode = name == "dlss" ? DlssFrameGenMode::Full : DlssFrameGenMode::Lite;
        return true;
    }
    for (auto q : {FrameGenQuality::Low, FrameGenQuality::Medium, FrameGenQuality::High})
        if (name == to_string(q)) {
            s.frame_gen = FrameGen::VfxFrameGen;
            s.frame_gen_quality = q;
            return true;
        }
    return false;
}

bool parse_cleanup(std::string_view name, Settings& s) noexcept
{
    auto dash = name.find('-');
    std::string_view kind = name.substr(0, dash);
    if (kind == "off" && dash == std::string_view::npos) {
        s.cleanup = Cleanup::Off;
        return true;
    }
    Cleanup c;
    if (kind == "denoise") c = Cleanup::Denoise;
    else if (kind == "deblur") c = Cleanup::Deblur;
    else return false;
    SuperResQuality q = s.cleanup_strength;
    if (dash != std::string_view::npos) {
        std::string_view st = name.substr(dash + 1);
        bool ok = false;
        for (auto v : {SuperResQuality::Low, SuperResQuality::Medium, SuperResQuality::High, SuperResQuality::Ultra})
            if (st == to_string(v)) q = v, ok = true;
        if (!ok) return false;
    }
    s.cleanup = c;
    s.cleanup_strength = q;
    return true;
}

bool parse_enhance(std::string_view name, Settings& s) noexcept
{
    if (name == "off") {
        s.enhance = Enhance::Off;
        return true;
    }
    if (!name.starts_with("dlss5")) return false;
    auto rest = name.substr(5);
    Dlss5Style st = Dlss5Style::Default;
    if (!rest.empty()) {
        if (rest[0] != '-') return false;
        rest = rest.substr(1);
        bool ok = false;
        for (auto v : {Dlss5Style::Default, Dlss5Style::Natural, Dlss5Style::Cinematic})
            if (rest == to_string(v)) st = v, ok = true;
        if (!ok) return false;
    }
    s.enhance = Enhance::Dlss5;
    s.dlss5_layers[0].style = st;
    return true;
}

// --- settings as text ------------------------------------------------------------------------------------------

namespace {

template <class E> struct Names {
    E value;
    std::string_view name;
};
constexpr Names<Upscaler> kUpscalers[] = {{Upscaler::Off, "off"}, {Upscaler::VfxSuperRes, "vsr"}, {Upscaler::Fsr1, "fsr"},
                                          {Upscaler::Nis, "nis"}, {Upscaler::Dlss, "dlss"}};
constexpr Names<SuperResQuality> kQualities[] = {{SuperResQuality::Bicubic, "bicubic"}, {SuperResQuality::Low, "low"},
                                                 {SuperResQuality::Medium, "medium"}, {SuperResQuality::High, "high"},
                                                 {SuperResQuality::Ultra, "ultra"}};
constexpr Names<DlssPreset> kPresets[] = {{DlssPreset::Auto, "auto"}, {DlssPreset::J, "j"}, {DlssPreset::K, "k"},
                                          {DlssPreset::L, "l"}, {DlssPreset::M, "m"}};
constexpr Names<Cleanup> kCleanups[] = {{Cleanup::Off, "off"}, {Cleanup::Denoise, "denoise"}, {Cleanup::Deblur, "deblur"}};
constexpr Names<FrameGen> kFrameGens[] = {{FrameGen::Off, "off"}, {FrameGen::VfxFrameGen, "vfx"}, {FrameGen::DlssFrameGen, "dlss"}};
constexpr Names<FrameGenQuality> kFgQualities[] = {{FrameGenQuality::Low, "low"}, {FrameGenQuality::Medium, "medium"},
                                                   {FrameGenQuality::High, "high"}};
constexpr Names<DlssFrameGenMode> kDlssFg[] = {{DlssFrameGenMode::Full, "full"}, {DlssFrameGenMode::Lite, "lite"}};
constexpr Names<LiveMode> kLiveModes[] = {{LiveMode::LowLatency, "low-latency"}, {LiveMode::Smooth, "smooth"}};
constexpr Names<Enhance> kEnhances[] = {{Enhance::Off, "off"}, {Enhance::Dlss5, "dlss5"}};
constexpr Names<Dlss5Placement> kPlacements[] = {{Dlss5Placement::Auto, "auto"}, {Dlss5Placement::BeforeUpscale, "before"},
                                                 {Dlss5Placement::AfterUpscale, "after"}};

template <class E, size_t N> std::string_view name_of(const Names<E> (&t)[N], E v)
{
    for (const auto& n : t)
        if (n.value == v) return n.name;
    return "?";
}
template <class E, size_t N> bool value_of(const Names<E> (&t)[N], std::string_view name, E& out)
{
    for (const auto& n : t)
        if (n.name == name) return out = n.value, true;
    return false;
}

std::string_view trim(std::string_view s)
{
    while (!s.empty() && (s.front() == ' ' || s.front() == '\t')) s.remove_prefix(1);
    while (!s.empty() && (s.back() == ' ' || s.back() == '\t' || s.back() == '\r')) s.remove_suffix(1);
    return s;
}

} // namespace

std::string settings_to_text(const Settings& s)
{
    std::string t;
    auto line = [&](std::string_view k, std::string_view v) { t += std::string(k) + " = " + std::string(v) + "\n"; };
    line("upscaler", name_of(kUpscalers, s.upscaler));
    line("vsr-quality", name_of(kQualities, s.super_res_quality));
    line("dlss-preset", name_of(kPresets, s.dlss_preset));
    line("sharpness", number(s.sharpness));
    line("cleanup", name_of(kCleanups, s.cleanup));
    line("cleanup-strength", name_of(kQualities, s.cleanup_strength));
    line("frame-gen", name_of(kFrameGens, s.frame_gen));
    line("fg-quality", name_of(kFgQualities, s.frame_gen_quality));
    line("dlss-fg", name_of(kDlssFg, s.dlss_frame_gen_mode));
    line("multiplier", std::to_string(s.frame_gen_multiplier));
    line("scene-cuts", s.scene_cut_detection ? "on" : "off");
    line("live-mode", name_of(kLiveModes, s.live_mode));
    line("enhance", name_of(kEnhances, s.enhance));
    line("enhance-at", name_of(kPlacements, s.dlss5_placement));
    for (int i = 0; i < std::clamp(s.dlss5_layer_count, 1, kMaxDlss5Layers); ++i)
        line("layer", dlss5_layer_spec(s.dlss5_layers[size_t(i)]));
    line("adjust", adjust_spec(s.adjust));
    if (!s.adjust.lut.empty()) line("lut", s.adjust.lut);
    return t;
}

bool settings_from_text(std::string_view text, Settings& out, std::string* error)
{
    Settings s = out;
    std::vector<Dlss5Layer> layers;
    int line_no = 0;
    auto bad = [&](std::string_view why) {
        if (error) *error = "line " + std::to_string(line_no) + ": " + std::string(why);
        return false;
    };
    while (!text.empty()) {
        const size_t nl = text.find('\n');
        std::string_view line = text.substr(0, nl);
        text = nl == std::string_view::npos ? std::string_view() : text.substr(nl + 1);
        ++line_no;
        line = trim(line);
        if (line.empty() || line.front() == '#') continue;  // (only whole-line comments: file names may hold '#')
        const size_t eq = line.find('=');
        if (eq == std::string_view::npos) return bad("expected key = value");
        const std::string_view k = trim(line.substr(0, eq)), v = trim(line.substr(eq + 1));
        const std::string why = "bad value for " + std::string(k) + ": " + std::string(v);
        auto num = [&](float lo, float hi, float& f) {
            const auto [p, ec] = std::from_chars(v.data(), v.data() + v.size(), f);
            return ec == std::errc() && p == v.data() + v.size() && std::isfinite(f) && f >= lo && f <= hi;
        };
        bool ok = true;
        if (k == "upscaler") ok = value_of(kUpscalers, v, s.upscaler);
        else if (k == "vsr-quality") ok = value_of(kQualities, v, s.super_res_quality);
        else if (k == "dlss-preset") ok = value_of(kPresets, v, s.dlss_preset);
        else if (k == "sharpness") ok = num(0, 1, s.sharpness);
        else if (k == "cleanup") ok = value_of(kCleanups, v, s.cleanup);
        else if (k == "cleanup-strength") ok = value_of(kQualities, v, s.cleanup_strength);
        else if (k == "frame-gen") ok = value_of(kFrameGens, v, s.frame_gen);
        else if (k == "fg-quality") ok = value_of(kFgQualities, v, s.frame_gen_quality);
        else if (k == "dlss-fg") ok = value_of(kDlssFg, v, s.dlss_frame_gen_mode);
        else if (k == "multiplier") {
            float m = 0;
            ok = num(0, 8, m) && m == std::floor(m);
            if (ok) s.frame_gen_multiplier = int(m);
        } else if (k == "scene-cuts") {
            ok = v == "on" || v == "off";
            s.scene_cut_detection = v == "on";
        } else if (k == "live-mode") ok = value_of(kLiveModes, v, s.live_mode);
        else if (k == "enhance") ok = value_of(kEnhances, v, s.enhance);
        else if (k == "enhance-at") ok = value_of(kPlacements, v, s.dlss5_placement);
        else if (k == "layer") {
            Dlss5Layer l;
            ok = layers.size() < size_t(kMaxDlss5Layers) && parse_dlss5_layer(v, l);
            if (ok) layers.push_back(l);
        } else if (k == "adjust") ok = parse_adjust(v, s.adjust);
        else if (k == "lut") s.adjust.lut = std::string(v);
        else return bad("unknown key " + std::string(k));
        if (!ok) return bad(why);
    }
    if (!layers.empty()) {
        s.dlss5_layers = {};
        std::copy(layers.begin(), layers.end(), s.dlss5_layers.begin());
        s.dlss5_layer_count = int(layers.size());
    }
    out = s;
    return true;
}

} // namespace nitid
