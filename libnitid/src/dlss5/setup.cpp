#include "dlss5/setup.hpp"

#include "core/runtime_search.hpp"

#include <dlfcn.h>

#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <fstream>
#include <regex>
#include <sstream>

namespace nitid::dlss5 {

namespace fs = std::filesystem;

namespace {

std::string env(const char* name)
{
    const char* v = std::getenv(name);
    return v ? v : "";
}

fs::path home() { return env("HOME"); }

fs::path xdg(const char* var, const char* fallback)
{
    std::string v = env(var);
    return v.empty() ? home() / fallback : fs::path(v);
}

fs::path library_dir()
{
    Dl_info info{};
    if (!dladdr(reinterpret_cast<void*>(&library_dir), &info) || !info.dli_fname) return {};
    return fs::path(info.dli_fname).parent_path();
}

bool is_file(const fs::path& p)
{
    std::error_code ec;
    return fs::is_regular_file(p, ec);
}

std::string first_line(const fs::path& p)
{
    std::ifstream f(p);
    std::string s;
    std::getline(f, s);
    return s;
}

// Steam library folders: the Steam folder itself plus the "path" entries of steamapps/libraryfolders.vdf.
std::vector<fs::path> library_folders(const fs::path& steam)
{
    std::vector<fs::path> out{steam};
    std::ifstream f(steam / "steamapps/libraryfolders.vdf");
    std::stringstream ss;
    ss << f.rdbuf();
    const std::string text = ss.str();
    static const std::regex path_re(R"re("path"\s+"([^"]+)")re");
    for (std::sregex_iterator it(text.begin(), text.end(), path_re), end; it != end; ++it) {
        fs::path p = (*it)[1].str();
        std::error_code ec;
        if (std::none_of(out.begin(), out.end(), [&](const fs::path& q) { return fs::equivalent(p, q, ec); }))
            out.push_back(p);
    }
    return out;
}

// Sort key: GE-Proton > Proton x.y > Experimental > other, newer first within a group.
struct Rank {
    int group;
    std::vector<int> version;
};
Rank rank(const std::string& name)
{
    std::vector<int> nums;
    static const std::regex num_re(R"(\d+)");
    for (std::sregex_iterator it(name.begin(), name.end(), num_re), end; it != end; ++it) nums.push_back(std::stoi(it->str()));
    if (name.starts_with("GE-Proton")) return {0, nums};
    if (std::regex_match(name, std::regex(R"(Proton \d+(\.\d+)*)"))) return {1, nums};
    if (name == "Proton - Experimental") return {2, nums};
    return {3, nums};
}

// A Proton's `version` file: "<build time> <name>".
std::string proton_version(const fs::path& dir)
{
    std::string v = first_line(dir / "version");
    if (auto sp = v.find(' '); sp != std::string::npos) v = v.substr(sp + 1);
    return v;
}

} // namespace

std::vector<Proton> find_protons(std::string* steam_dir)
{
    std::vector<fs::path> steams;
    for (const fs::path& p : {home() / ".local/share/Steam", home() / ".steam/steam", home() / ".steam/root",
                              home() / ".var/app/com.valvesoftware.Steam/data/Steam"}) {
        std::error_code ec;
        if (!fs::is_directory(p / "steamapps", ec)) continue;
        if (std::none_of(steams.begin(), steams.end(), [&](const fs::path& q) { return fs::equivalent(p, q, ec); }))
            steams.push_back(p);
    }
    if (steam_dir) *steam_dir = steams.empty() ? std::string() : steams.front().string();

    std::vector<fs::path> dirs;
    for (const auto& s : steams) {
        for (const auto& lib : library_folders(s)) dirs.push_back(lib / "steamapps/common");
        dirs.push_back(s / "compatibilitytools.d");
    }
    dirs.push_back("/usr/share/steam/compatibilitytools.d");

    std::vector<Proton> out;
    for (const auto& d : dirs) {
        std::error_code ec;
        for (auto& e : fs::directory_iterator(d, ec)) {
            if (!is_file(e.path() / "proton")) continue;
            const std::string name = e.path().filename().string();
            if (std::any_of(out.begin(), out.end(), [&](const Proton& p) { return p.name == name; })) continue;
            out.push_back({name, e.path().string(), proton_version(e.path())});
        }
    }
    std::sort(out.begin(), out.end(), [](const Proton& a, const Proton& b) {
        Rank ra = rank(a.name), rb = rank(b.name);
        if (ra.group != rb.group) return ra.group < rb.group;
        if (ra.version != rb.version) return ra.version > rb.version;
        return a.name < b.name;
    });
    return out;
}

std::string dll_install_path() { return (xdg("XDG_DATA_HOME", ".local/share") / "nitid/dlss5/nvngx_dlssnr.dll").string(); }

bool locate(const std::string& proton, Setup& out, std::string* why)
{
    auto fail = [&](std::string msg) {
        if (why) *why = std::move(msg);
        return false;
    };
    // The helper: $NITID_DLSS5_HELPER_DIR (only there), <libdir>/nitid/dlss5, then the build tree (developer builds).
    std::vector<fs::path> helper_dirs;
    if (std::string e = env("NITID_DLSS5_HELPER_DIR"); !e.empty()) helper_dirs.push_back(e);
    else {
        if (auto lib = library_dir(); !lib.empty()) helper_dirs.push_back(lib / "nitid/dlss5");
        if (*NITID_DLSS5_DEV_HELPER_DIR) helper_dirs.push_back(NITID_DLSS5_DEV_HELPER_DIR);
    }
    out.helper_dir.clear();
    for (const auto& d : helper_dirs)
        if (is_file(d / "nitid-dlss5-helper.exe") && is_file(d / "nvngx.dll")) {
            out.helper_dir = d.string();
            break;
        }
    if (out.helper_dir.empty()) return fail("the DLSS 5 helper is not part of this build");

    // NVIDIA's DLL: $NITID_DLSS5_DLL, else what nitid-setup-dlss5 installed.
    out.dll = env("NITID_DLSS5_DLL");
    if (!out.dll.empty() && !is_file(out.dll)) return fail("NITID_DLSS5_DLL: " + out.dll + " not found");
    if (out.dll.empty()) out.dll = dll_install_path();
    if (!is_file(out.dll))
        return fail("NVIDIA's nvngx_dlssnr.dll is not installed (not in " + runtime_search::pretty(fs::path(out.dll).parent_path().string()) +
                    "): run nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll with your own copy (Nitid can't download it)");

    // Proton.
    std::string steam;
    const auto protons = find_protons(&steam);
    out.steam_dir = steam;
    std::string want = proton.empty() ? env("NITID_PROTON") : proton;
    if (!want.empty() && is_file(fs::path(want) / "proton")) {
        const fs::path d = fs::path(want);
        out.proton = {d.filename().string(), d.string(), proton_version(d)};
    } else if (!want.empty()) {
        auto it = std::find_if(protons.begin(), protons.end(), [&](const Proton& p) { return p.name == want; });
        if (it == protons.end())
            return fail("Proton \"" + want + "\" not found in Steam" + (proton.empty() ? " (NITID_PROTON)" : ""));
        out.proton = *it;
    } else if (!protons.empty()) {
        out.proton = protons.front();
    } else {
        return fail("no Proton found (install one in Steam)");
    }
    out.cache_dir = (xdg("XDG_CACHE_HOME", ".cache") / "nitid/dlss5").string();
    return true;
}

} // namespace nitid::dlss5
