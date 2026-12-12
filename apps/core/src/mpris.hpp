#pragma once

// Desktop media controls (MPRIS, 0.14): the player shows up in the desktop's media widget, lock screen and
// notification area, and headphone / keyboard media buttons work even when its window doesn't have the focus.
//
// D-Bus runs on its own thread with its own connection (libdbus, loaded at run time like libnitid does for the
// screen-capture portal), so the desktop always gets an answer, even while the window isn't being drawn. The
// player publishes its state once per frame (publish()); requests from the desktop are queued and the player runs
// them on its own thread (take_commands()).
//
// Bus name: org.mpris.MediaPlayer2.nitid.instance<pid> (one per running player).
#include <chrono>
#include <cstdint>
#include <memory>
#include <string>
#include <vector>

namespace nitid_app {

struct MprisState {
    bool has_source = false;
    bool live = false;
    bool paused = true;
    bool ended = false;          // the file played to its end (and nothing played next)
    double position = 0;         // seconds
    double duration = 0;         // seconds, 0: unknown
    double speed = 1;
    double volume = 1;           // 1 = 100 %
    bool muted = false;
    std::string title;           // the file name without its extension
    std::string url;             // file:// URL, "" for live input
    std::uint64_t track = 0;     // changes every time a file opens
    std::uint64_t seeks = 0;     // changes every time the position jumps (a seek)
    bool can_next = false;
    bool can_previous = false;
    std::chrono::steady_clock::time_point at = std::chrono::steady_clock::now();  // when position was read
};

struct MprisCommand {
    enum Kind { Play, Pause, PlayPause, Stop, Next, Previous, SeekBy, SetPosition, SetVolume, SetRate, OpenUri, Quit };
    MprisCommand(Kind k, double v = 0) : kind(k), value(v) {}
    Kind kind;
    double value = 0;            // seconds (SeekBy, SetPosition), volume, rate
    std::uint64_t track = 0;     // SetPosition: the track it is for
    std::string text;            // OpenUri: the path
};

class Mpris {
public:
    // identity: the name shown ("Nitid"); desktop_entry: the .desktop file's name without ".desktop" (its icon).
    Mpris(std::string identity, std::string desktop_entry);
    ~Mpris();
    Mpris(const Mpris&) = delete;
    Mpris& operator=(const Mpris&) = delete;

    // Connects to the session bus, takes the bus name and starts the thread. false: *error says why.
    bool start(std::string* error);
    const std::string& bus_name() const;

    void publish(const MprisState& state);
    std::vector<MprisCommand> take_commands();

private:
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

// "file:///a%20b.mp4" -> "/a b.mp4"; "" if it isn't a local file URL. A plain path is returned as it is.
std::string path_from_uri(const std::string& uri);
// "/a b.mp4" -> "file:///a%20b.mp4"
std::string uri_from_path(const std::string& path);

} // namespace nitid_app
