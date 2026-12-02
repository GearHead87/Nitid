#pragma once

// Shared by the searches for NVIDIA's runtimes (vfx_api.cpp, dlss/runtime.cpp): the folders searched and why each
// is on the list, and paths written the way a user reads them, for messages and `nitid-cli info`.
#include <algorithm>
#include <cstdlib>
#include <filesystem>
#include <string>
#include <string_view>
#include <vector>

namespace nitid::runtime_search {

// A folder to search, and why it is on the list ("set by NITID_DLSS_DIR", "installed for all users", ...).
struct Place {
    std::string dir;
    std::string why;
};

// Adds a folder once (the first reason wins).
inline void add(std::vector<Place>& places, const std::string& dir, std::string why)
{
    if (dir.empty() || std::ranges::any_of(places, [&](const Place& p) { return p.dir == dir; })) return;
    places.push_back({dir, std::move(why)});
}

// The folder next to libnitid: a distro package's /usr/lib/nitid/... is for all users; otherwise it's part of this
// copy of Nitid (a tarball's lib/, /opt/nitid/lib).
inline std::string why_next_to_nitid(const std::string& dir)
{
    return dir.starts_with("/usr/lib/nitid/") ? "installed for all users" : "next to Nitid";
}

// Without "..", and ~ for the home folder: /home/me/.local/share/nitid/dlss -> ~/.local/share/nitid/dlss.
inline std::string pretty(const std::string& raw)
{
    const std::string path = std::filesystem::path(raw).lexically_normal().string();
    const char* h = std::getenv("HOME");
    if (!h || !*h) return path;
    std::string_view home(h);
    if (path.size() > home.size() && path.starts_with(home) && path[home.size()] == '/')
        return "~" + path.substr(home.size());
    return path;
}

// "a, b, c" (pretty paths).
inline std::string list(const std::vector<Place>& places)
{
    std::string s;
    for (const auto& p : places) s += (s.empty() ? "" : ", ") + pretty(p.dir);
    return s;
}

} // namespace nitid::runtime_search
