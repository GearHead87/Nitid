#pragma once

// The settings options shared by nitid and nitid-cli (bench, export): registers them on a CLI11 app and builds the
// Settings from them: the app's defaults (or --preset NAME), then each option that was given on the command line,
// so a preset can be adjusted ("--preset Film --adjust sharpen=0.2").
#include <CLI/CLI.hpp>
#include <nitid/settings.hpp>

#include <string>
#include <vector>

namespace nitid_apps {

class SettingsOptions {
public:
    // base: the app's defaults (what the settings are without options).
    void add(CLI::App& app, const nitid::Settings& base)
    {
        base_ = base;
        auto check_with = [](auto parse, const char* what) {
            return [parse, what](const std::string& v) {
                nitid::Settings t;
                return parse(v, t) ? std::string() : std::string("can't read ") + what + " " + v;
            };
        };
        opt_preset_ = app.add_option("--preset", preset_, "Start from a saved preset (" + nitid::preset_dir() +
                                                              "); options given as well change it");
        opt_upscale_ = app.add_option("--upscale", upscale_,
                                      "Upscaling: VSR (AI) quality bicubic, low, medium, high, ultra; dlss (or dlss-j/k/l/m for a "
                                      "DLSS preset); fsr; nis; off")
                           ->check(check_with([](const std::string& v, nitid::Settings& t) { return nitid::parse_upscaling(v, t); },
                                              "--upscale"));
        opt_frame_gen_ = app.add_option("--frame-gen", frame_gen_,
                                        "Frame generation: VFX quality low, medium, high; dlss or dlss-lite (DLSS frame generation); off")
                             ->check(check_with([](const std::string& v, nitid::Settings& t) { return nitid::parse_frame_gen(v, t); },
                                                "--frame-gen"));
        opt_multiplier_ = app.add_option("--multiplier", multiplier_,
                                         "Frame gen multiplier: 2..6, or 0 = one frame per display refresh (DLSS: the step closest to it)")
                              ->check(CLI::Range(0, 8));
        opt_cleanup_ = app.add_option("--cleanup", cleanup_, "Same-size VFX clean-up when not upscaling: off, denoise[-low..-ultra], deblur[-...]")
                           ->check(check_with([](const std::string& v, nitid::Settings& t) { return nitid::parse_cleanup(v, t); },
                                              "--cleanup"));
        opt_sharpness_ = app.add_option("--sharpness", sharpness_, "FSR / NIS sharpening, 0 to 1")->check(CLI::Range(0.0f, 1.0f));
        opt_enhance_ = app.add_option("--enhance", enhance_, "DLSS 5 (neural rendering, runs under Proton): off, dlss5, dlss5-natural, dlss5-cinematic")
                           ->check(CLI::IsMember({"off", "dlss5", "dlss5-default", "dlss5-natural", "dlss5-cinematic"}));
        opt_intensity_ = app.add_option("--enhance-intensity", intensity_, "DLSS 5 strength (first layer), 0 to 1")
                             ->check(CLI::Range(0.0f, 1.0f));
        opt_layers_ = app.add_option("--enhance-layer", layers_,
                                     "DLSS 5 layer (repeat for up to 4, each runs on the previous one's result): comma-separated "
                                     "key=value, keys style (default/natural/cinematic), intensity, tone, structure (0-1), skin (0-2, "
                                     "auto = as structure), strength, light, colour (0-2), e.g. style=natural,intensity=0.8 "
                                     "--enhance-layer style=cinematic,strength=0.5. Turns DLSS 5 on")
                          ->allow_extra_args(false);
        opt_enhance_at_ = app.add_option("--enhance-at", enhance_at_, "DLSS 5 when upscaling: auto (after up to 1440p, before above), before, after")
                              ->check(CLI::IsMember({"auto", "before", "after"}));
        opt_adjust_ = app.add_option("--adjust", adjust_,
                                     "Picture adjustments, comma-separated key=value: aa=fxaa, sharpen (0-1), brightness (-0.5-0.5), "
                                     "contrast, saturation (0-2), gamma (0.2-5), temperature (-1 cool - 1 warm), lut-strength (0-1); "
                                     "e.g. aa=fxaa,sharpen=0.3,contrast=1.1")
                          ->check([](const std::string& v) {
                              nitid::Adjust a;
                              return nitid::parse_adjust(v, a) ? std::string() : "can't read --adjust " + v;
                          });
        opt_lut_ = app.add_option("--lut", lut_, "Picture: a .cube 3D LUT file (strength: --adjust lut-strength=...)")
                       ->check(CLI::ExistingFile);
        opt_no_cuts_ = app.add_flag("--no-scene-cuts", no_cuts_, "Turn off scene-cut detection");
        opt_live_mode_ = app.add_option("--live-mode", live_mode_, "Live input: low-latency (newest frame) or smooth (frame generation, ~1 frame later)")
                             ->check(CLI::IsMember({"low-latency", "smooth"}));
    }

    // The settings: base or preset, then the options given. Returns an error message (empty if fine).
    std::string build(nitid::Settings& out) const
    {
        nitid::Settings s = base_;
        std::string err;
        if (opt_preset_->count() && !nitid::load_preset(preset_, s, &err)) return err;
        if (opt_upscale_->count()) nitid::parse_upscaling(upscale_, s);  // (values checked while parsing)
        if (opt_frame_gen_->count()) nitid::parse_frame_gen(frame_gen_, s);
        if (opt_multiplier_->count()) s.frame_gen_multiplier = multiplier_;
        if (opt_cleanup_->count()) nitid::parse_cleanup(cleanup_, s);
        if (opt_sharpness_->count()) s.sharpness = sharpness_;
        if (opt_enhance_->count()) nitid::parse_enhance(enhance_, s);
        if (opt_intensity_->count()) s.dlss5_layers[0].intensity = intensity_;
        if (opt_layers_->count() && !nitid::set_dlss5_layers(layers_, s, &err)) return err;
        if (opt_enhance_at_->count())
            s.dlss5_placement = enhance_at_ == "before"  ? nitid::Dlss5Placement::BeforeUpscale
                                : enhance_at_ == "after" ? nitid::Dlss5Placement::AfterUpscale
                                                         : nitid::Dlss5Placement::Auto;
        if (opt_adjust_->count()) nitid::parse_adjust(adjust_, s.adjust);  // keeps the LUT file
        if (opt_lut_->count()) s.adjust.lut = lut_;
        if (opt_no_cuts_->count()) s.scene_cut_detection = false;
        if (opt_live_mode_->count()) s.live_mode = live_mode_ == "smooth" ? nitid::LiveMode::Smooth : nitid::LiveMode::LowLatency;
        out = s;
        return {};
    }

private:
    nitid::Settings base_;
    std::string preset_, upscale_, frame_gen_, cleanup_, enhance_, enhance_at_, adjust_, lut_, live_mode_;
    float sharpness_ = 0.5f, intensity_ = 1.0f;
    int multiplier_ = 0;
    bool no_cuts_ = false;
    std::vector<std::string> layers_;
    CLI::Option *opt_preset_ = nullptr, *opt_upscale_ = nullptr, *opt_frame_gen_ = nullptr, *opt_multiplier_ = nullptr,
                *opt_cleanup_ = nullptr, *opt_sharpness_ = nullptr, *opt_enhance_ = nullptr, *opt_intensity_ = nullptr,
                *opt_layers_ = nullptr, *opt_enhance_at_ = nullptr, *opt_adjust_ = nullptr, *opt_lut_ = nullptr,
                *opt_no_cuts_ = nullptr, *opt_live_mode_ = nullptr;
};

} // namespace nitid_apps
