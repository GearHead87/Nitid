#pragma once

// The GUI apps' command line (nitid and nitid-qt take the same options): what to open, recording, the virtual
// camera, the window, sound, and the test hooks.
#include <nitid/nitid.hpp>

#include <cstdint>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace nitid_app {

struct AppOptions {
    // Files or folders to play (0.13: a playlist). Empty: start with the "open a file" screen. One file: its folder's
    // videos become the playlist (unless folder_playlist is off), starting at it.
    std::vector<std::string> files;
    bool folder_playlist = true; // one file: play the other videos in its folder after it (--no-folder turns it off)
    bool auto_next = true;       // at the end of a file, play the next one in the playlist (--no-next)
    bool mpris = true;           // show up in the desktop's media controls (--no-mpris)
    int resume = -1;             // continue files where they were left: -1 auto (off in test runs), 0 off, 1 on
    // Sound track (0.13): a number in the list from 1, or a language; empty = the file's default track
    std::string audio_track;
    std::string pipewire;        // live input from a PipeWire node (id, name or serial) instead of a file
    bool capture_screen = false; // live input: screen capture through the desktop portal
    bool remember_capture = false; // let the desktop remember the screen/window choice (default: ask every time)
    // Recording (F9): file name (start recording at once), folder, codec, quality
    std::string record_file;
    std::string record_dir;      // empty: ~/Videos/Nitid (XDG_VIDEOS_DIR)
    nitid::VideoCodec record_codec = nitid::VideoCodec::Hevc;
    int record_quality = 23;
    // Virtual camera (F10): device ("" = first v4l2loopback), size; camera_start: on from the start (--camera)
    bool camera_start = false;
    std::string camera_device;
    uint32_t camera_w = 1920, camera_h = 1080;
    // Subtitles (0.11): files to load with the video (--sub), which track (--sub-track: "off", a number in the list
    // from 1, or a language; empty = by the preferred languages, else the file's default / forced track), preferred
    // languages (--sub-lang, else subtitles.conf), delay, and style changes (--sub-style key=value, as in
    // subtitles.conf). Style: subtitles.conf, then these.
    std::vector<std::string> sub_files;
    std::string sub_track;
    std::vector<std::string> sub_langs;
    bool sub_langs_given = false;
    double sub_delay_ms = 0;
    bool sub_delay_given = false;
    std::vector<std::string> sub_style;
    nitid::Settings settings;
    nitid::OpenOptions open;
    bool fullscreen = false;
    int width = 0, height = 0;   // 0 = fit the video into 80% of the screen
    double start_s = 0;          // start playing at this time
    double speed = 1.0;          // playback speed, 0.25 .. 4 (0.12)
    double volume = 1.0;         // linear gain
    double audio_delay_ms = 0;   // + = sound later
    double compare_split = 0.5;  // compare mode: where the line is (0..1)
    bool exit_at_end = false;    // quit when the video ends (default: stay on the last frame)
    double quit_after_s = 0;     // > 0: close after this long (for tests); prints a final report
    bool print_stats = false;    // one stats line per second on the terminal
    bool validation = false;
    std::string proton;          // DLSS 5: Proton to run the helper with (empty: the best one in Steam)
    // On-screen controls: shown unless --capture-at is used (test images show the video only) or forced.
    int ui = -1;                 // -1 auto, 0 off, 1 on
    // Test hook: save the window image at these playback times (seconds) to "<prefix>_<time>s.ppm".
    std::vector<double> capture_at;
    std::string capture_prefix = "nitid_capture";
    // Test hook: seek while playing. Each entry: {seconds since start of the run, target position}.
    std::vector<std::pair<double, double>> test_seeks;
    // Test hook: pause while playing. Each entry: {seconds since start of the run, pause length in seconds}.
    std::vector<std::pair<double, double>> test_pauses;
    // Test hook: press keys while playing. Each entry: {seconds since start of the run, SDL key name, e.g. "H"}.
    std::vector<std::pair<double, std::string>> test_keys;
    // Test hook: open these panels at start ("settings", "stats", "help").
    std::vector<std::string> test_panels;
};

// Reads the command line into `o`. Returns -1 to go on, or the exit code (--help, --version, --keys, a mistake).
// app_name: the program's name in --help ("nitid", "nitid-qt").
int parse_app_options(int argc, char** argv, std::string_view app_name, AppOptions& o);

} // namespace nitid_app
