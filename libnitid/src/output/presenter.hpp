#pragma once

// Window output, as the engine sees it: one frame per display refresh. Two kinds:
//  - SwapchainPresenter: Nitid owns the window's swapchain (nitid: SDL window, ImGui overlay drawn into it).
//  - TexturePresenter: the app's UI toolkit owns the swapchain (nitid-qt: Qt Quick on Nitid's Vulkan device); the
//    engine draws the same window picture into an image the app samples.
#include "pipeline/frame_layout.hpp"

#include <nitid/window.hpp>

#include <cuda.h>

#include <cstdint>
#include <string>

namespace nitid::subs {
struct Image;
}

namespace nitid::output {

class Presenter {
public:
    virtual ~Presenter() = default;

    virtual void resize(pipeline::Size window) = 0;
    virtual pipeline::Size window_size() const = 0;

    // One frame: `frame` is an RGBA8 GPU buffer of `size` (0: black), shown scaled and letterboxed. Compare mode:
    // `orig` (source size) on the left of the split (0..1 of the picture's width). Returns the ms spent on the copy.
    virtual double present(CUdeviceptr frame, pipeline::Size size, CUdeviceptr orig, pipeline::Size orig_size, float split) = 0;
    double present(CUdeviceptr frame, pipeline::Size size) { return present(frame, size, 0, {}, 0.5f); }

    // Subtitles for the next present() (drawn over the picture, under the overlay); nullptr = none. The image must
    // stay valid until present() returns.
    void set_subtitles(const subs::Image* image) { subtitles_ = image; }
    virtual void set_overlay(OverlayCallback) {}
    virtual VkFormat format() const = 0;
    virtual uint32_t image_count() const = 0;
    // Test hook: saves the next window picture as a PPM file.
    virtual void capture_next(const std::string& ppm_path) = 0;

    virtual uint64_t missed_refreshes() const = 0;
    virtual pipeline::Rect video_rect() const = 0;  // where the picture is in the window (pixels)
    // How long after present() a frame reaches the screen (lines the sound up with the picture).
    virtual double display_latency_s() const = 0;
    virtual double measured_fps() const = 0;
    virtual void set_refresh_period(double s) = 0;
    virtual void reset_stats() = 0;

protected:
    const subs::Image* subtitles_ = nullptr;
};

} // namespace nitid::output
