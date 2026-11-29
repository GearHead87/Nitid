// nitid-cli presets: list, show, save and delete presets (named settings, ~/.config/nitid/presets).
//
//   nitid-cli presets                       list them
//   nitid-cli presets show NAME             print one (its settings as text)
//   nitid-cli presets save NAME [options]   save the settings the options give (same options as bench / nitid)
//   nitid-cli presets delete NAME
#include "commands/commands.hpp"
#include "settings_options.hpp"

#include <nitid/nitid.hpp>

#include <memory>
#include <print>

namespace nitid_cli {

namespace {

struct PresetsOptions {
    std::string action = "list";
    std::string name;
    nitid_apps::SettingsOptions settings;
};

int run(const PresetsOptions& o)
{
    std::string err;
    if (o.action == "list") {
        const auto names = nitid::list_presets();
        std::println("Presets in {}:", nitid::preset_dir());
        if (names.empty()) std::println("  (none; save one with: nitid-cli presets save NAME [options], or in the player's Settings panel)");
        for (const auto& n : names) std::println("  {}", n);
        return 0;
    }
    if (o.name.empty()) {
        std::println(stderr, "nitid-cli presets {}: give a preset name", o.action);
        return 2;
    }
    if (o.action == "show") {
        nitid::Settings s;
        if (!nitid::load_preset(o.name, s, &err)) return std::println(stderr, "nitid-cli: {}", err), 1;
        std::print("{}", nitid::settings_to_text(s));
        return 0;
    }
    if (o.action == "save") {
        nitid::Settings s;
        if (err = o.settings.build(s); !err.empty()) return std::println(stderr, "nitid-cli: {}", err), 2;
        if (!nitid::save_preset(o.name, s, &err)) return std::println(stderr, "nitid-cli: {}", err), 1;
        std::println("saved preset \"{}\" in {}", o.name, nitid::preset_dir());
        return 0;
    }
    if (!nitid::delete_preset(o.name, &err)) return std::println(stderr, "nitid-cli: {}", err), 1;
    std::println("deleted preset \"{}\"", o.name);
    return 0;
}

} // namespace

Runner add_presets_command(CLI::App& app)
{
    auto o = std::make_shared<PresetsOptions>();
    auto* cmd = app.add_subcommand("presets", "List, show, save or delete presets (named settings for nitid --preset)");
    cmd->add_option("action", o->action, "list, show, save, delete")->check(CLI::IsMember({"list", "show", "save", "delete"}));
    cmd->add_option("name", o->name, "Preset name");
    o->settings.add(*cmd, nitid::Settings{});  // save: the player's defaults, changed by the options given
    return [cmd, o]() -> int { return *cmd ? run(*o) : -1; };
}

} // namespace nitid_cli
