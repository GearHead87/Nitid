// nitid-cli info [file]: what this machine supports, and what Nitid sees in a file.
#include "commands/commands.hpp"

#include <nitid/nitid.hpp>

#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <memory>
#include <print>

namespace nitid_cli {

namespace {

// Without "..", and ~ for the home folder, as in libnitid's messages.
std::string pretty(const std::string& raw)
{
    const std::string path = std::filesystem::path(raw).lexically_normal().string();
    const char* h = std::getenv("HOME");
    if (!h || !*h || !path.starts_with(h) || path.size() <= std::strlen(h) || path[std::strlen(h)] != '/') return path;
    return "~" + path.substr(std::strlen(h));
}

} // namespace

Runner add_info_command(CLI::App& app)
{
    auto* cmd = app.add_subcommand("info", "Show the GPU, the AI effects available and (optionally) a file's details");
    auto file = std::make_shared<std::string>();
    cmd->add_option("file", *file, "Video file to inspect")->check(CLI::ExistingFile);
    return [cmd, file]() -> int {
        if (!*cmd) return -1;
        auto engine = nitid::Engine::create();
        const auto& c = engine->capabilities();
        std::println("libnitid        {}", nitid::version());
        std::println("GPU             {} (driver {})", c.gpu_name, c.driver_version);
        // "  from <folder> (why)": which copy was used, e.g. one chosen by NITID_VFX_DIR in a shell startup file
        auto from = [](const std::string& dir, const std::string& why) {
            std::println("  from          {} ({})", pretty(dir), why);
        };
        if (c.vfx_version.empty()) {
            std::println("VFX runtime     not found: {}", c.vfx_error);
        } else {
            std::println("VFX runtime     {}", c.vfx_version);
            from(c.vfx_dir, c.vfx_found_by);
        }
        std::println("AI upscaling    {}", c.super_res ? "yes (VFX Video Super Resolution)" : "no");
        std::println("Frame gen       {}", c.frame_gen ? "yes (VFX Video Frame Generation)" : "no");
        if (c.dlss_version.empty()) {
            std::println("DLSS            not available: {}", c.dlss_error);
        } else {
            std::println("DLSS            {}", c.dlss_version);
            from(c.dlss_dir, c.dlss_found_by);
            std::println("  upscaling     {}", c.dlss_super_res ? "yes (DLSS Super Resolution)" : "no");
            if (c.dlss_frame_gen)
                std::println("  frame gen     yes (DLSS Frame Generation, up to {}x)", c.dlss_max_multiplier);
            else
                std::println("  frame gen     no (needs an RTX 40 / 50 GPU)");
        }
        std::println("Optical flow    {}", c.optical_flow ? "yes (VK_NV_optical_flow)" : "no");
        if (c.dlss5) {
            std::println("DLSS 5          available (neural rendering, helper under Proton {})", c.dlss5_proton);
            std::println("  DLL           {}", pretty(c.dlss5_dll));
            std::println("  helper        {}", pretty(c.dlss5_helper_dir));
        } else {
            std::println("DLSS 5          not available: {}", c.dlss5_error);
        }
        if (!c.protons.empty()) {
            std::string list;
            for (const auto& p : c.protons) list += (list.empty() ? "" : ", ") + p;
            std::println("Protons         {}", list);
        }
        if (!file->empty()) {
            auto s = engine->open_file(*file);
            std::println("File            {}", s.name);
            std::println("  video         {} {}x{} @ {:.3f} fps, {:.1f} s", s.codec, s.width, s.height, s.fps, s.duration_s);
            std::println("  decoder       {}", s.decoder);
        }
        return 0;
    };
}

} // namespace nitid_cli
