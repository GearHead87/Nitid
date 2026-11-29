// nitid-cli: Nitid without a window (export, virtual camera, benchmarks, presets).
//
//   nitid-cli info [file]
//   nitid-cli bench <file> [--upscale high] [--frame-gen medium] [--scale 2] [-o out.mkv] ...
//   nitid-cli presets [list|show|save|delete] [NAME] [settings options]
//   nitid-cli export <file> -o out.mkv [settings options] [--codec hevc] [--quality 23] ...
//   nitid-cli camera <file> [--device /dev/video42] [settings options]   (virtual camera)
#include "commands/commands.hpp"

#include <nitid/nitid.hpp>

#include <print>

int main(int argc, char** argv)
{
    CLI::App app{"nitid-cli: Nitid's AI video pipeline without a window", "nitid-cli"};
    app.require_subcommand(1);
    app.set_version_flag("--version", std::string(nitid::version()));
    std::vector<nitid_cli::Runner> commands = {nitid_cli::add_info_command(app), nitid_cli::add_bench_command(app),
                                               nitid_cli::add_presets_command(app), nitid_cli::add_export_command(app),
                                               nitid_cli::add_camera_command(app)};
    CLI11_PARSE(app, argc, argv);
    try {
        for (auto& run : commands)
            if (int rc = run(); rc >= 0) return rc;
    } catch (const nitid::Error& e) {
        std::println(stderr, "nitid-cli: {}", e.what());
        return 1;
    }
    return 0;
}
