// Presets: named settings in $XDG_CONFIG_HOME/nitid/presets/<name>.preset (settings_to_text format).
#include <nitid/settings.hpp>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <sstream>
#include <system_error>

namespace nitid {

namespace fs = std::filesystem;

std::string preset_dir()
{
    fs::path base;
    if (const char* x = std::getenv("XDG_CONFIG_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = fs::path(h) / ".config";
    else return {};
    return (base / "nitid" / "presets").string();
}

bool valid_preset_name(std::string_view name) noexcept
{
    if (name.empty() || name.size() > 64 || name.front() == '.' || name.front() == ' ' || name.back() == ' ') return false;
    return std::none_of(name.begin(), name.end(), [](char c) { return c == '/' || c == '\0' || c == '\n' || c == '\r'; });
}

namespace {

bool path_for(const std::string& name, fs::path& out, std::string* error)
{
    if (!valid_preset_name(name)) {
        if (error) *error = "not a valid preset name: \"" + name + "\" (1-64 characters, no '/')";
        return false;
    }
    const std::string dir = preset_dir();
    if (dir.empty()) {
        if (error) *error = "no home folder (set XDG_CONFIG_HOME or HOME)";
        return false;
    }
    out = fs::path(dir) / (name + ".preset");
    return true;
}

} // namespace

std::vector<std::string> list_presets()
{
    std::vector<std::string> names;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(preset_dir(), ec))
        if (e.is_regular_file(ec) && e.path().extension() == ".preset") names.push_back(e.path().stem().string());
    std::sort(names.begin(), names.end());
    return names;
}

bool save_preset(const std::string& name, const Settings& s, std::string* error)
{
    fs::path p;
    if (!path_for(name, p, error)) return false;
    std::error_code ec;
    fs::create_directories(p.parent_path(), ec);
    const fs::path tmp = p.string() + ".tmp";
    {
        std::ofstream f(tmp);
        f << "# Nitid preset \"" << name << "\" (nitid --preset \"" << name << "\")\n" << settings_to_text(s);
        if (!f) {
            if (error) *error = "can't write " + tmp.string();
            return false;
        }
    }
    fs::rename(tmp, p, ec);  // whole file or nothing
    if (ec) {
        if (error) *error = "can't write " + p.string() + ": " + ec.message();
        return false;
    }
    return true;
}

bool load_preset(const std::string& name, Settings& s, std::string* error)
{
    fs::path p;
    if (!path_for(name, p, error)) return false;
    std::ifstream f(p);
    if (!f) {
        if (error) *error = "no preset \"" + name + "\" (" + p.string() + ")";
        return false;
    }
    std::ostringstream ss;
    ss << f.rdbuf();
    Settings t;  // over the defaults
    std::string err;
    if (!settings_from_text(ss.str(), t, &err)) {
        if (error) *error = p.string() + ": " + err;
        return false;
    }
    s = t;
    return true;
}

bool delete_preset(const std::string& name, std::string* error)
{
    fs::path p;
    if (!path_for(name, p, error)) return false;
    std::error_code ec;
    if (!fs::remove(p, ec)) {
        if (error) *error = ec ? ec.message() : "no preset \"" + name + "\"";
        return false;
    }
    return true;
}

} // namespace nitid
