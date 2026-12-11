#pragma once

#include <nitid/export.hpp>
#include <nitid/settings.hpp>
#include <nitid/source.hpp>
#include <nitid/stats.hpp>
#include <nitid/subtitles.hpp>
#include <nitid/window.hpp>

#include <cstdint>
#include <memory>
#include <span>
#include <string>
#include <vector>

namespace nitid {

struct EngineOptions {
    // Vulkan instance extensions the app's window system needs (e.g. from SDL_Vulkan_GetInstanceExtensions).
    // Leave empty for headless use.
    std::vector<std::string> instance_extensions;
    bool validation = false;     // enable VK_LAYER_KHRONOS_validation if installed
    // Folder with the NVIDIA VFX runtime (libVideoFX.so and friends): only that folder. Empty: $NITID_VFX_DIR (also
    // only there), else the usual places (the per-user copy, next to libnitid, /usr/lib/nitid/vfx, a developer
    // build's). If none works, AI effects are reported as unavailable (Capabilities::vfx_error says where it looked).
    std::string vfx_runtime_dir;
    // Proton for DLSS 5 (Settings::enhance): a folder name from Steam ("GE-Proton11-12", "Proton 11.0") or a path.
    // Empty: $NITID_PROTON, then the best one found (newest GE-Proton, then newest Proton).
    std::string proton;
};

// Recording / export (0.8): NVENC through FFmpeg.
enum class VideoCodec : std::uint8_t { H264, Hevc, Av1 };
NITID_EXPORT std::string_view to_string(VideoCodec c) noexcept;
NITID_EXPORT bool parse_video_codec(std::string_view name, VideoCodec& c) noexcept;  // "h264", "hevc", "av1"

struct RecordOptions {
    std::string path;                    // .mkv, .mp4 or .mov (the container follows the extension)
    VideoCodec codec = VideoCodec::Hevc;
    int quality = 23;                    // constant quality (NVENC CQ): lower = better and bigger (1..51, AV1 1..63)
    int bitrate_kbps = 0;                // > 0: this average bitrate instead of constant quality
    bool audio = true;                   // files: copy the sound of the part recorded (no re-encoding)
};

struct RecordResult {
    std::string path;
    std::int64_t frames = 0;
    double duration_s = 0;
    std::uint64_t bytes = 0;
    std::string audio;  // "copied (aac)", "none (the file has no sound)", "off"
    std::string ended;  // why it ended, if not by stop_recording(): "seeking ends a recording", ...
};

// Virtual camera (0.8): Nitid's picture as a webcam through v4l2loopback.
struct CameraOptions {
    std::string device;                // /dev/videoN; empty = the first v4l2loopback device
    std::uint32_t width = 1920, height = 1080;  // the camera's size (the picture is scaled to fit, black bars)
    double max_fps = 60;
};

// What this machine can do. Filled in by Engine::create().
struct Capabilities {
    std::string gpu_name;
    std::string driver_version;
    std::string vfx_version;     // empty if the VFX runtime was not found
    std::string vfx_error;       // why VFX is unavailable, if it is
    bool super_res = false;      // VFX Video Super Resolution can be used
    bool frame_gen = false;      // VFX Video Frame Generation can be used (needs RTX 40/50)

    // NVIDIA DLSS (Nitid's DLSS module + NVIDIA's DLSS runtime: nitid-dlss-runtime or nitid-setup-dlss). Known once the GPU device
    // exists: right after create() for headless use, after attach_window() for a window.
    std::string dlss_version;     // DLSS SDK version, empty if DLSS can't be used
    std::string dlss_error;       // why DLSS is unavailable, if it is
    bool dlss_super_res = false;  // DLSS Super Resolution (RTX 20 and newer)
    bool dlss_frame_gen = false;  // DLSS Frame Generation (RTX 40 and newer)
    int dlss_max_multiplier = 0;  // DLSS frame generation: 2 (RTX 40) .. 6 (RTX 50)
    bool optical_flow = false;    // hardware optical flow (motion for DLSS)

    // DLSS 5 (DLSS Neural Rendering, Settings::enhance): runs in a helper under Proton. "Available" means all its
    // pieces were found (the helper, nvngx_dlssnr.dll, a Proton); whether it starts shows in Stats::enhance_note.
    bool dlss5 = false;
    std::string dlss5_error;   // why DLSS 5 is unavailable, if it is
    std::string dlss5_proton;  // the Proton it will use, e.g. "GE-Proton11-12 (GE-Proton11-12)"
    std::vector<std::string> protons;  // every Proton found, best first

    // Where each runtime was found, and why that folder ("installed for all users", "your user's copy, from
    // nitid-setup-vfx", "set by NITID_VFX_DIR", ...). Empty when it wasn't found.
    std::string vfx_dir, vfx_found_by;
    std::string dlss_dir, dlss_found_by;
    std::string dlss5_dll, dlss5_helper_dir;  // DLSS 5: NVIDIA's DLL and Nitid's helper
};

// The Nitid engine: input -> AI upscaling -> AI frame generation -> window or CPU buffer.
//
// One engine plays one source at a time. Not thread-safe: call it from one thread (the app's
// render loop). Errors are thrown as nitid::Error.
class NITID_EXPORT Engine {
public:
    static std::unique_ptr<Engine> create(const EngineOptions& options = {});
    ~Engine();
    Engine(const Engine&) = delete;
    Engine& operator=(const Engine&) = delete;

    const Capabilities& capabilities() const noexcept;

    // --- Input -------------------------------------------------------------------------------
    SourceInfo open_file(const std::string& path, const OpenOptions& options = {});
    // Live input from PipeWire: `target` is a node id, name or serial (e.g. a test pattern from gst-launch). Returns
    // at once; frames start when the stream connects (Stats::capture_status). Window output only.
    SourceInfo open_pipewire(const std::string& target);
    // Screen capture: the desktop's dialog asks which screen or window to share (every time, unless
    // options.remember). Returns at once; Stats::capture_status shows progress. Window output only.
    SourceInfo open_screen_capture(const ScreenCaptureOptions& options = {});
    void close_source();
    bool has_source() const noexcept;
    SourceInfo source_info() const;  // the open source (it changes when another sound track is chosen)

    // --- Settings and stats --------------------------------------------------------------------
    void set_settings(const Settings& settings);
    const Settings& settings() const noexcept;
    Stats stats() const;
    void reset_stats();

    // Waits (up to timeout_s) until effects that start in the background are running: DLSS 5's helper. Returns false
    // if one failed or is still starting (Stats::enhance_note says why). Headless use: call before rendering, so the
    // first frames are not left unprocessed. (Window output doesn't need it: frames show unprocessed meanwhile.)
    bool wait_for_effects(double timeout_s = 120);

    void set_paused(bool paused);
    bool paused() const noexcept;
    // Playback speed (0.12), 0.25 .. 4 (1 = normal), for files in a window: the picture moves that much faster or
    // slower (frame generation fills slow motion), the sound keeps its pitch. Kept for the next file. Live input and
    // headless output (export) always run at 1.
    void set_speed(double speed);
    double speed() const noexcept;

    // Jumps to `seconds` (clamped to the source; frame-exact). Playback continues from there (or stays paused,
    // showing that frame). Takes from a few ms to ~0.3 s (decoding from the keyframe before the target).
    void seek(double seconds);
    double position() const noexcept;  // seconds

    // Sound (window output). Volume is a linear gain (0..1, more amplifies); delay moves the sound against the
    // picture (+ = later), for speakers / headphones whose real delay differs from what they report.
    void set_volume(float gain);
    void set_muted(bool muted);
    void set_audio_delay(double seconds);
    float volume() const noexcept;
    bool muted() const noexcept;
    double audio_delay() const noexcept;

    // --- Sound tracks and chapters (0.13) ------------------------------------------------------------
    // The open file's sound tracks, in the file's order (live input has none).
    std::vector<AudioTrack> audio_tracks() const;
    // Plays this track from now on (window output: at once, at the picture's position; recordings started later and
    // exports copy it). Throws nitid::Error if the file has no such track or it can't be played.
    void select_audio_track(int id);
    int audio_track() const noexcept;  // the track played (OpenOptions::audio_track, else the file's default); -1: none
    // The open file's chapters, in order (none for most files and for live input).
    std::vector<Chapter> chapters() const;

    // --- Subtitles (0.11) -------------------------------------------------------------------------
    // The open file's tracks, then the files loaded with load_subtitle_file(). Live input has none.
    std::vector<SubtitleTrack> subtitle_tracks() const;
    // Loads an external subtitle file for the open file (text files in SubtitleStyle::encoding); returns its track id.
    // Throws nitid::Error with the reason (not a subtitle file, wrong encoding ...). The same file again is read again
    // (after changing the encoding) and keeps its id.
    int load_subtitle_file(const std::string& path);
    // Shows a track (-1: none). One of the file's own tracks: the lines around now (and, after a seek, around the new
    // position) are read again in the background, so a line that began earlier shows at once.
    void select_subtitle(int id);
    int subtitle() const noexcept;  // the track shown, -1: none
    // How subtitles look (and their delay). Window output draws them over the picture after upscaling and frame
    // generation, at the window's resolution; recordings and the camera get them when style.burn_in; headless
    // output (export) always gets the selected track.
    void set_subtitle_style(const SubtitleStyle& style);
    const SubtitleStyle& subtitle_style() const noexcept;

    // --- Window output -------------------------------------------------------------------------
    // Shows frames in the app's window, paced to its refresh rate (Vulkan FIFO).
    void attach_window(const WindowTarget& target);
    void resize_window(std::uint32_t width, std::uint32_t height);
    void set_refresh_rate(double hz);
    // Renders and presents one display refresh. Blocks until the display can take a new frame.
    // Returns false when the source has ended (and is not looping); the last frame stays on screen.
    bool render_frame();
    // Compare mode (Settings::compare): where the window splits original | Nitid, 0..1 of the picture's width.
    void set_compare_split(float split);
    float compare_split() const noexcept;
    // Overlay: the app draws on top of the video (on-screen controls). nullptr = none.
    void set_overlay(OverlayCallback overlay);
    VulkanDevice vulkan_device() const;
    // Test hook: saves the next window image (exactly what is presented; texture output: the picture without the
    // app's UI) as a PPM file.
    void capture_next_window_frame(const std::string& ppm_path);

    // --- Texture output (0.9) ------------------------------------------------------------------------
    // Instead of attach_window(), for an app whose UI toolkit owns the swapchain (nitid-qt). Creates the device
    // (with the swapchain extension for the app; EngineOptions::instance_extensions must hold the app's surface
    // extensions); the app then uses vulkan_device() for its own rendering. resize_window(), set_refresh_rate(),
    // compare mode, recording, the camera and the test hook work as with a window.
    void attach_texture_output(const TextureTarget& target);
    TextureImage texture_image() const;  // changes only when resize_window() changes the size
    // Once per display refresh, from the render thread: renders the frame for the coming refresh and records the
    // commands that draw it into texture_image() into `cmd` (one of the app's, recording, outside a render pass,
    // submitted on vulkan_device().queue before the image is sampled). Returns what render_frame() returns.
    bool render_texture_frame(VkCommandBuffer cmd);

    // --- Headless output -----------------------------------------------------------------------
    // Produces frames at source fps x multiplier (or source fps with frame gen off), as fast as possible.
    // width/height 0 = source size.
    void set_headless_output(std::uint32_t width, std::uint32_t height);
    std::uint32_t headless_width() const noexcept;
    std::uint32_t headless_height() const noexcept;
    double headless_fps() const noexcept;
    // Produces the next output frame. If rgba is not empty (width*height*4 bytes), the frame is copied
    // into it. Returns false at the end of the source.
    bool render_headless(std::span<std::uint8_t> rgba = {});

    // --- Recording (0.8) ---------------------------------------------------------------------------
    // Headless output: every frame render_headless() produces from now on is encoded (constant frame rate =
    // headless_fps()), with the file's sound from the current position.
    // Window output: the picture shown (not the overlay), from the next frame on, at the work size; each new frame
    // shown is encoded. Files: the recording's time is the video's (pausing pauses it) and the file's sound is
    // copied; seeking, or the picture size changing, ends the recording (see last_recording()). Live input: video
    // only, timed by arrival.
    // Throws nitid::Error if the file or the encoder can't be started (window output: at the next frame, then the
    // error is in last_recording().ended).
    void start_recording(const RecordOptions& options);
    RecordResult stop_recording();  // finishes the file (also done when the source closes)
    bool recording() const noexcept;
    RecordResult last_recording() const;  // the last finished recording (window output: also one the engine ended)

    // --- Virtual camera (0.8) ----------------------------------------------------------------------
    // From now on every frame shown (window output; also while paused, up to max_fps) or produced (headless) goes to
    // a v4l2loopback device as YUYV. Works with screen capture too. Throws nitid::Error if the device can't be used
    // (it says how to load v4l2loopback).
    void start_camera(const CameraOptions& options);
    void stop_camera();
    bool camera_active() const noexcept;

private:
    Engine();
    bool end_of_source();
    bool render_live();
    struct Impl;
    std::unique_ptr<Impl> impl_;
};

} // namespace nitid
