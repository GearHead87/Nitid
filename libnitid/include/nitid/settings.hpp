#pragma once

#include <nitid/export.hpp>

#include <array>
#include <cstdint>
#include <string>
#include <string_view>
#include <vector>

namespace nitid {

// How the video is scaled to the output size.
enum class Upscaler : std::uint8_t {
    Off,          // no AI upscaling; the frame is scaled to the window with a plain bilinear blit
    VfxSuperRes,  // NVIDIA VFX Video Super Resolution (AI; RTX GPUs with the VFX runtime)
    Fsr1,         // AMD FidelityFX FSR 1 (EASU + RCAS sharpening): spatial, any NVIDIA GPU
    Nis,          // NVIDIA Image Scaling: spatial, up to 2x (larger windows: the rest is a plain blit)
    Dlss,         // NVIDIA DLSS Super Resolution (AI, temporal; RTX GPUs with the DLSS runtime), up to 3x; at the
                  // video's own size it runs as DLAA (anti-aliasing / temporal clean-up)
};

// DLSS model. Auto = M when upscaling (the best on video with motion vectors at 1.5x and 2x) and K at the same size
// (DLAA), from Nitid's tests (tests/v0.5/03); NVIDIA's own defaults (K up to 1.5x, M at 2x, L at 3x) are for games.
enum class DlssPreset : std::uint8_t { Auto = 0, J = 10, K = 11, L = 12, M = 13 };

// VFX Video Super Resolution quality levels (values match the SDK's QualityLevel).
enum class SuperResQuality : std::uint8_t { Bicubic = 0, Low = 1, Medium = 2, High = 3, Ultra = 4 };

// Same-size clean-up with VFX VSR's restoration models, used when no upscaling is needed (the window is not larger
// than the video). Upscaling modes already clean up compression artifacts while they upscale.
enum class Cleanup : std::uint8_t {
    Off,
    Denoise,  // removes noise and compression artifacts (VSR modes 8-11)
    Deblur,   // sharpens soft video (VSR modes 12-15)
};

// How extra frames are made between real video frames.
enum class FrameGen : std::uint8_t {
    Off,
    VfxFrameGen,  // NVIDIA VFX Video Frame Generation (RTX 40/50): frames at any moment (one per display refresh)
    DlssFrameGen, // NVIDIA DLSS Frame Generation (RTX 40: 2x, RTX 50: up to 6x): 1..5 frames evenly between real ones
};

// DLSS Frame Generation model.
enum class DlssFrameGenMode : std::uint8_t {
    Full,  // the full model (finds motion itself)
    Lite,  // "lite candidate blending" with Nitid's optical-flow motion vectors: much cheaper
};

// VFX Video Frame Generation modes (values match the SDK's Mode).
enum class FrameGenQuality : std::uint8_t { Low = 0, Medium = 1, High = 2 };

// A look applied to every real frame after upscaling (before frame generation).
enum class Enhance : std::uint8_t {
    Off,
    Dlss5,  // NVIDIA DLSS Neural Rendering ("DLSS 5"): re-renders lighting, skin and materials. Runs NVIDIA's Windows
            // DLL in a helper under Proton (Steam); needs nvngx_dlssnr.dll (nitid-setup-dlss5). Same size in and out.
};

// DLSS 5 looks.
enum class Dlss5Style : std::uint8_t { Default = 0, Natural = 1, Cinematic = 2 };

// One DLSS 5 layer. Layers run one after another, each on the previous layer's result (0.7+; Veyra-style stacking).
// The model settings are read when the layer's effect is created: changing one re-creates it (~0.1 s). The mix
// settings act on every frame: they keep a part of what the layer changed, split into brightness and colour.
struct Dlss5Layer {
    bool enabled = true;                         // false: skipped (kept in the list)
    // model
    Dlss5Style style = Dlss5Style::Default;
    float intensity = 1.0f;                      // 0 (none) to 1 (the model's full effect)
    float local_tone = 1.0f;                     // 0..1: how much the model changes local light and shade
    float local_structure = 1.0f;                // 0..1: how much it changes local detail and texture
    float skin = -1.0f;                          // 0..2: skin detail; below 0 (default) it follows local_structure
    // mix: input + strength * (light * brightness change + colour * colour change)
    float strength = 1.0f;                       // 0..2: how much of the layer's change is kept (1 = all of it)
    float light = 1.0f;                          // 0..2: the brightness part of the change
    float colour = 1.0f;                         // 0..2: the colour part of the change
    bool operator==(const Dlss5Layer&) const = default;
    bool tuned() const;                          // anything besides style and intensity differs from the defaults
};
inline constexpr int kMaxDlss5Layers = 4;

// Where DLSS 5 runs when the video is upscaled. On the upscaled frame it adds the most fine detail but costs more
// (4K: 15 ms per frame); on the source frame it is much cheaper (1080p: 4.8 ms) and looks close (tests/v0.6/02).
enum class Dlss5Placement : std::uint8_t {
    Auto,           // after upscaling up to 2560x1440, before upscaling above that and for live input
    BeforeUpscale,
    AfterUpscale,
};

// Picture adjustments on every real frame, after upscaling and DLSS 5, before frame generation (0.8). Each is off at
// its default value. Order: anti-aliasing, sharpening, colour (temperature, contrast, brightness, saturation,
// gamma), then the LUT.
enum class AntiAlias : std::uint8_t { Off, Fxaa };
struct Adjust {
    AntiAlias anti_alias = AntiAlias::Off;
    float sharpen = 0.0f;       // 0..1 (FSR 1's RCAS; 1 = strongest)
    float brightness = 0.0f;    // -0.5..0.5, added
    float contrast = 1.0f;      // 0..2: an S-curve through black, mid grey and white (nothing clips)
    float saturation = 1.0f;    // 0..2 (0 = black and white)
    float gamma = 1.0f;         // 0.2..5 (above 1 brightens the mid-tones)
    float temperature = 0.0f;   // -1 (cooler) .. 1 (warmer)
    std::string lut;            // a .cube 3D LUT file ("" = none)
    float lut_strength = 1.0f;  // 0..1
    bool operator==(const Adjust&) const = default;
    bool active() const { return !(*this == Adjust{}) && (anti_alias != AntiAlias::Off || sharpen > 0 || colour() || !lut.empty()); }
    bool colour() const { return brightness != 0 || contrast != 1 || saturation != 1 || gamma != 1 || temperature != 0; }
};

// Live input (screen capture): how frames are shown.
enum class LiveMode : std::uint8_t {
    LowLatency,  // the newest captured frame, as soon as it is ready (frame generation not used)
    Smooth,      // frame generation between the last two captured frames: smoother motion, ~one frame later
};

// Everything the user can change while playing. Cheap to copy; apply with Engine::set_settings().
struct Settings {
    Upscaler upscaler = Upscaler::VfxSuperRes;
    SuperResQuality super_res_quality = SuperResQuality::High;
    // FSR 1 / NIS sharpening, 0 (none) to 1 (strongest).
    float sharpness = 0.5f;
    DlssPreset dlss_preset = DlssPreset::Auto;
    // Clean-up when the video is shown at its own size (needs the VFX runtime). Strength: low..ultra.
    Cleanup cleanup = Cleanup::Off;
    SuperResQuality cleanup_strength = SuperResQuality::Medium;  // Low..Ultra (Bicubic is treated as Low)

    FrameGen frame_gen = FrameGen::VfxFrameGen;
    FrameGenQuality frame_gen_quality = FrameGenQuality::Medium;
    DlssFrameGenMode dlss_frame_gen_mode = DlssFrameGenMode::Full;
    // Output frames per source frame. 0 = one new frame for every display refresh (window output only;
    // headless output treats 0 as 2). DLSS frame generation makes whole steps (2x..6x): 0 picks the step closest to
    // the display refresh (e.g. 24 fps at 165 Hz: 6x).
    int frame_gen_multiplier = 0;

    Enhance enhance = Enhance::Off;
    // DLSS 5 layers: the first dlss5_layer_count (1..kMaxDlss5Layers) are used, in order.
    std::array<Dlss5Layer, kMaxDlss5Layers> dlss5_layers{};
    int dlss5_layer_count = 1;
    Dlss5Placement dlss5_placement = Dlss5Placement::Auto;

    Adjust adjust;  // sharpening, anti-aliasing, colour, LUT

    // Nitid's own scene-cut detector. On a cut, frame generation holds the old shot instead of morphing
    // between two unrelated pictures. (The SDK's automatic detection is always off: see spike V3.)
    bool scene_cut_detection = true;

    // Side by side: the original (plainly scaled) on the left, Nitid's picture on the right, split at
    // Engine::set_compare_split() (window output only).
    bool compare = false;

    // Live input only (screen capture).
    LiveMode live_mode = LiveMode::LowLatency;

    bool operator==(const Settings&) const = default;
};

NITID_EXPORT std::string_view to_string(Upscaler) noexcept;
NITID_EXPORT std::string_view to_string(SuperResQuality) noexcept;
NITID_EXPORT std::string_view to_string(FrameGen) noexcept;
NITID_EXPORT std::string_view to_string(Cleanup) noexcept;
NITID_EXPORT std::string_view to_string(LiveMode) noexcept;
NITID_EXPORT std::string_view to_string(FrameGenQuality) noexcept;
NITID_EXPORT std::string_view to_string(DlssPreset) noexcept;
NITID_EXPORT std::string_view to_string(DlssFrameGenMode) noexcept;
NITID_EXPORT std::string_view to_string(Enhance) noexcept;
NITID_EXPORT std::string_view to_string(Dlss5Style) noexcept;
NITID_EXPORT std::string_view to_string(Dlss5Placement) noexcept;
// Short description of the chosen look, e.g. "off", "DLSS 5", "DLSS 5 natural 50%", "DLSS 5 x2 (natural + cinematic 70%)".
NITID_EXPORT std::string enhance_name(const Settings& s);
// Layers that run (within the count and enabled).
NITID_EXPORT int dlss5_active_layers(const Settings& s) noexcept;
// Short description of one layer: "default", "natural 50%", "cinematic tuned".
NITID_EXPORT std::string dlss5_layer_name(const Dlss5Layer& l);
// A layer as text, the settings that differ from the defaults: "style=natural,intensity=0.7,skin=1.2,colour=0.5"
// ("default" if none). parse_dlss5_layer() reads it back: comma-separated key=value with the keys style
// (default/natural/cinematic), intensity, tone, structure, skin (a number, or "auto": follows structure), strength,
// light, colour, and
// the words "on" / "off". Starts from the defaults. Returns false on an unknown key or a value out of range.
NITID_EXPORT std::string dlss5_layer_spec(const Dlss5Layer& l);
NITID_EXPORT bool parse_dlss5_layer(std::string_view spec, Dlss5Layer& l) noexcept;
// Sets the whole layer list from 1..kMaxDlss5Layers specs (as above) and turns DLSS 5 on. On failure returns false
// and leaves `s` unchanged; *error says which spec was wrong.
NITID_EXPORT bool set_dlss5_layers(const std::vector<std::string>& specs, Settings& s, std::string* error = nullptr);
// Short description of the chosen frame generation, e.g. "VFX medium", "DLSS", "DLSS lite", "off".
NITID_EXPORT std::string frame_gen_name(const Settings& s);

// Short description of the chosen upscaler, e.g. "VSR high", "FSR 1", "NIS", "DLSS", "DLSS preset K", "off".
NITID_EXPORT std::string upscaling_name(const Settings& s);

// Picture adjustments as text, the values that differ from the defaults (the LUT file is not part of it):
// "aa=fxaa,sharpen=0.3,contrast=1.1" ("default" if none). parse_adjust() reads it back (keys: aa (off/fxaa), sharpen,
// brightness, contrast, saturation, gamma, temperature, lut-strength), starting from the defaults but keeping the
// LUT file. Returns false on an unknown key or a value out of range, leaving `a` unchanged.
NITID_EXPORT std::string adjust_spec(const Adjust& a);
NITID_EXPORT bool parse_adjust(std::string_view spec, Adjust& a) noexcept;
// Short description: "off", "FXAA, sharpen 30%, colour", "LUT film.cube 80%".
NITID_EXPORT std::string adjust_name(const Adjust& a);

// --- Settings as text and presets (0.8) ----------------------------------------------------------------------------
// One "key = value" per line, lines starting with '#' are comments; the format of preset files. Every setting except `compare` (a
// view). Keys: upscaler (off/vsr/fsr/nis/dlss), vsr-quality, dlss-preset (auto/j/k/l/m), sharpness, cleanup
// (off/denoise/deblur), cleanup-strength, frame-gen (off/vfx/dlss), fg-quality, dlss-fg (full/lite), multiplier,
// scene-cuts (on/off), live-mode (low-latency/smooth), enhance (off/dlss5), enhance-at (auto/before/after), layer
// (one line per DLSS 5 layer, as dlss5_layer_spec), adjust (as adjust_spec), lut (a file).
NITID_EXPORT std::string settings_to_text(const Settings& s);
// Reads such text over `s`: keys that aren't there keep their value; "layer" lines, if any, replace the layer list.
// Returns false on an unknown key or a bad value (*error: which line), leaving `s` unchanged.
NITID_EXPORT bool settings_from_text(std::string_view text, Settings& s, std::string* error = nullptr);

// Presets: named settings in $XDG_CONFIG_HOME/nitid/presets/<name>.preset (~/.config/...). A name is 1..64
// characters without '/' and not starting with '.'.
NITID_EXPORT std::string preset_dir();
NITID_EXPORT std::vector<std::string> list_presets();  // sorted
NITID_EXPORT bool valid_preset_name(std::string_view name) noexcept;
NITID_EXPORT bool save_preset(const std::string& name, const Settings& s, std::string* error = nullptr);
// Loads a preset over the defaults (so settings it doesn't mention are the defaults).
NITID_EXPORT bool load_preset(const std::string& name, Settings& s, std::string* error = nullptr);
NITID_EXPORT bool delete_preset(const std::string& name, std::string* error = nullptr);

// Parse the names apps use on the command line and in presets.
//   upscaling:        "off", "fsr", "nis", "dlss" (or "dlss-j", "dlss-k", "dlss-l", "dlss-m" for a preset),
//                     or VSR quality "bicubic", "low", "medium", "high", "ultra"
//   frame generation: "off", "low", "medium", "high" (VFX), "dlss", "dlss-lite"
// Sets both the on/off choice and the quality in `s`. Returns false if the name is unknown.
NITID_EXPORT bool parse_upscaling(std::string_view name, Settings& s) noexcept;
NITID_EXPORT bool parse_frame_gen(std::string_view name, Settings& s) noexcept;
//   clean-up:         "off", "denoise", "deblur", optionally with a strength: "denoise-high", "deblur-low"
NITID_EXPORT bool parse_cleanup(std::string_view name, Settings& s) noexcept;
//   enhance:          "off", "dlss5", "dlss5-natural", "dlss5-cinematic" (the default style: "dlss5" or "dlss5-default");
//                     the style is set on the first layer
NITID_EXPORT bool parse_enhance(std::string_view name, Settings& s) noexcept;

} // namespace nitid
