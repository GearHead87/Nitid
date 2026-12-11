#include "playlist.hpp"

#include <algorithm>
#include <array>
#include <cctype>
#include <filesystem>
#include <string_view>

namespace nitid_app {

namespace fs = std::filesystem;

bool is_video_file(const std::string& path)
{
    static constexpr std::array<std::string_view, 17> kExt = {".mp4", ".mkv", ".webm", ".mov", ".m4v", ".avi", ".ts", ".m2ts", ".mts",
                                                              ".flv", ".wmv", ".mpg", ".mpeg", ".ogv", ".3gp", ".vob", ".mxf"};
    std::string e = fs::path(path).extension().string();
    std::transform(e.begin(), e.end(), e.begin(), [](unsigned char c) { return char(std::tolower(c)); });
    return std::find(kExt.begin(), kExt.end(), e) != kExt.end();
}

bool natural_less(const std::string& a, const std::string& b)
{
    size_t i = 0, j = 0;
    while (i < a.size() && j < b.size()) {
        const unsigned char ca = a[i], cb = b[j];
        if (std::isdigit(ca) && std::isdigit(cb)) {
            // Compare the numbers: skip leading zeros, then the longer one is bigger, then digit by digit.
            size_t ia = i, jb = j;
            while (ia < a.size() && a[ia] == '0') ++ia;
            while (jb < b.size() && b[jb] == '0') ++jb;
            size_t ea = ia, eb = jb;
            while (ea < a.size() && std::isdigit(static_cast<unsigned char>(a[ea]))) ++ea;
            while (eb < b.size() && std::isdigit(static_cast<unsigned char>(b[eb]))) ++eb;
            if (ea - ia != eb - jb) return ea - ia < eb - jb;
            if (int c = a.compare(ia, ea - ia, b, jb, eb - jb); c != 0) return c < 0;
            i = ea, j = eb;
            continue;
        }
        const int la = std::tolower(ca), lb = std::tolower(cb);
        if (la != lb) return la < lb;
        ++i, ++j;
    }
    if ((a.size() - i) != (b.size() - j)) return a.size() - i < b.size() - j;
    return a < b;  // equal ignoring case and zeros: any fixed order
}

std::vector<std::string> folder_videos(const std::string& dir)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& e : fs::directory_iterator(dir.empty() ? "." : dir, ec)) {
        if (!e.is_regular_file(ec) || !is_video_file(e.path().string())) continue;
        const std::string name = e.path().filename().string();
        if (name.starts_with(".")) continue;  // hidden files (partial downloads, macOS ._ files)
        out.push_back(e.path().string());
    }
    std::sort(out.begin(), out.end(), [](const std::string& x, const std::string& y) {
        return natural_less(fs::path(x).filename().string(), fs::path(y).filename().string());
    });
    return out;
}

std::vector<std::string> expand_paths(const std::vector<std::string>& paths)
{
    std::vector<std::string> out;
    std::error_code ec;
    for (const auto& p : paths) {
        if (fs::is_directory(p, ec)) {
            for (auto& f : folder_videos(p)) out.push_back(std::move(f));
        } else {
            out.push_back(p);
        }
    }
    return out;
}

bool same_file(const std::string& a, const std::string& b)
{
    if (a == b) return true;
    std::error_code ec;
    const bool eq = fs::equivalent(a, b, ec);
    return !ec && eq;
}

} // namespace nitid_app
