#pragma once

// Resume where you left off (0.13): the position in each file the players stopped at, in
// $XDG_STATE_HOME/nitid/resume (~/.local/state/nitid/resume), one line per file, the most recent first.
//
// A file watched to (nearly) the end, or left in its first seconds, is forgotten: next time it starts from the
// beginning. The file is read and written whole on every change (it is small), so two players running at once don't
// undo each other's entries.
#include <optional>
#include <string>

namespace nitid_app {

class ResumeStore {
public:
    explicit ResumeStore(std::string path = default_path());
    static std::string default_path();

    // Where to continue `file`, if it was left part-way.
    std::optional<double> position(const std::string& file) const;
    // Stopped at `position_s` of `duration_s` (0: unknown): remembered, or forgotten near the start or the end.
    void remember(const std::string& file, double position_s, double duration_s);
    void forget(const std::string& file);

    // The rules: worth resuming from `position_s`?
    static bool worth_keeping(double position_s, double duration_s);

    static constexpr double kMinPosition = 10;  // seconds: less than this starts from the beginning
    static constexpr int kMaxEntries = 500;     // the oldest are dropped

private:
    std::string path_;
};

// The key a file is stored under: its absolute path, symlinks resolved.
std::string resume_key(const std::string& file);

} // namespace nitid_app
