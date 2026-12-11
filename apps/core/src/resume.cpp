#include "resume.hpp"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <filesystem>
#include <format>
#include <fstream>
#include <sstream>
#include <unistd.h>
#include <vector>

namespace nitid_app {

namespace fs = std::filesystem;

namespace {

struct Entry {
    long long when = 0;  // unix time it was saved
    double position = 0, duration = 0;
    std::string path;
};

std::vector<Entry> read_entries(const std::string& path)
{
    std::vector<Entry> out;
    std::ifstream f(path);
    for (std::string line; std::getline(f, line);) {
        if (line.empty() || line[0] == '#') continue;
        // when <tab> position <tab> duration <tab> path (the path may hold anything but a newline)
        std::istringstream in(line);
        Entry e;
        std::string when, pos, dur;
        if (!std::getline(in, when, '\t') || !std::getline(in, pos, '\t') || !std::getline(in, dur, '\t') || !std::getline(in, e.path))
            continue;
        try {
            e.when = std::stoll(when);
            e.position = std::stod(pos);
            e.duration = std::stod(dur);
        } catch (...) {
            continue;
        }
        if (!e.path.empty()) out.push_back(std::move(e));
    }
    return out;
}

void write_entries(const std::string& path, std::vector<Entry> entries)
{
    std::stable_sort(entries.begin(), entries.end(), [](const Entry& a, const Entry& b) { return a.when > b.when; });
    if (entries.size() > size_t(ResumeStore::kMaxEntries)) entries.resize(size_t(ResumeStore::kMaxEntries));
    std::error_code ec;
    fs::create_directories(fs::path(path).parent_path(), ec);
    // Written next to it, then renamed over it: a crash never leaves half a file.
    const std::string tmp = std::format("{}.{}.tmp", path, getpid());
    {
        std::ofstream f(tmp, std::ios::trunc);
        if (!f) return;
        f << "# Nitid: where to resume each video (nitid and nitid-qt write this file; delete it to forget them all)\n";
        for (const auto& e : entries) f << std::format("{}\t{:.3f}\t{:.3f}\t{}\n", e.when, e.position, e.duration, e.path);
        if (!f) {
            fs::remove(tmp, ec);
            return;
        }
    }
    fs::rename(tmp, path, ec);
    if (ec) fs::remove(tmp, ec);
}

long long unix_now()
{
    return std::chrono::duration_cast<std::chrono::seconds>(std::chrono::system_clock::now().time_since_epoch()).count();
}

} // namespace

std::string resume_key(const std::string& file)
{
    std::error_code ec;
    fs::path p = fs::weakly_canonical(fs::absolute(file, ec), ec);
    return (ec ? fs::absolute(file) : p).string();
}

ResumeStore::ResumeStore(std::string path) : path_(std::move(path)) {}

std::string ResumeStore::default_path()
{
    fs::path base;
    if (const char* x = std::getenv("XDG_STATE_HOME"); x && *x) base = x;
    else if (const char* h = std::getenv("HOME"); h && *h) base = fs::path(h) / ".local" / "state";
    else base = ".";
    return (base / "nitid" / "resume").string();
}

bool ResumeStore::worth_keeping(double pos, double dur)
{
    if (pos < kMinPosition) return false;
    // Near the end counts as watched: the last 15 s, or the last 5 % (the credits of a film).
    if (dur > 0 && pos >= std::min(dur - 15, dur * 0.95)) return false;
    return true;
}

std::optional<double> ResumeStore::position(const std::string& file) const
{
    const std::string key = resume_key(file);
    for (const auto& e : read_entries(path_))
        if (e.path == key) return worth_keeping(e.position, e.duration) ? std::optional<double>(e.position) : std::nullopt;
    return std::nullopt;
}

void ResumeStore::remember(const std::string& file, double pos, double dur)
{
    if (!worth_keeping(pos, dur)) return forget(file);
    const std::string key = resume_key(file);
    auto entries = read_entries(path_);
    std::erase_if(entries, [&](const Entry& e) { return e.path == key; });
    entries.push_back({unix_now(), pos, dur, key});
    write_entries(path_, std::move(entries));
}

void ResumeStore::forget(const std::string& file)
{
    const std::string key = resume_key(file);
    auto entries = read_entries(path_);
    const size_t before = entries.size();
    std::erase_if(entries, [&](const Entry& e) { return e.path == key; });
    if (entries.size() != before) write_entries(path_, std::move(entries));
}

} // namespace nitid_app
