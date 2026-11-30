#pragma once

// Window output for apps whose UI toolkit owns the swapchain (nitid-qt: Qt Quick on Nitid's Vulkan device).
//
// The engine draws the same window picture SwapchainPresenter would (black, letterboxed video, compare split) into
// one image the app samples, recording the commands into the app's command buffer (begin()) on the device's render
// queue; the app presents. The image stays the same between frames (resize() replaces it), so the app wraps it once.
//
// Sync: CUDA's copy into the upload buffer is finished on the CPU before the commands are recorded; the upload
// buffers rotate over kSlots frames so a frame still on the GPU (the app has up to 2 in flight) is never
// overwritten; the target image is written and read on one queue, ordered by barriers.
#include "output/presenter.hpp"
#include "output/subtitle_layer.hpp"
#include "output/video_blit.hpp"

#include <array>
#include <memory>
#include <cstdint>
#include <string>

namespace nitid::output {

class TexturePresenter final : public Presenter {
public:
    // display_latency_s: how long after present() a frame reaches the screen; 0 = 3 refresh periods.
    TexturePresenter(gpu::VulkanContext& vk, gpu::CudaContext& cuda, pipeline::Size window, double display_latency_s);
    ~TexturePresenter() override;
    TexturePresenter(const TexturePresenter&) = delete;
    TexturePresenter& operator=(const TexturePresenter&) = delete;

    // The app's command buffer for the next present() (recording, outside a render pass); end() forgets it.
    void begin(VkCommandBuffer cmd) { cmd_ = cmd; }
    void end() { cmd_ = VK_NULL_HANDLE; }
    VkImage image() const { return target_; }  // VK_FORMAT_R8G8B8A8_UNORM, SHADER_READ_ONLY_OPTIMAL between frames

    void resize(pipeline::Size window) override;  // replaces the image (waits for the GPU)
    pipeline::Size window_size() const override { return window_; }
    using Presenter::present;
    double present(CUdeviceptr frame, pipeline::Size size, CUdeviceptr orig, pipeline::Size orig_size, float split) override;
    VkFormat format() const override { return VK_FORMAT_R8G8B8A8_UNORM; }
    uint32_t image_count() const override { return 1; }
    // Saves the picture of the next present() (read back a few frames later, once the app's GPU work is done).
    void capture_next(const std::string& ppm_path) override { capture_path_ = ppm_path; }

    // Timing is what the engine can see without the swapchain: the time between present() calls. The app's
    // render loop blocks on its swapchain (FIFO), so that is the display's rhythm; a gap > 1.5 refreshes is a miss.
    uint64_t missed_refreshes() const override { return missed_; }
    pipeline::Rect video_rect() const override { return video_rect_; }
    double display_latency_s() const override;
    double measured_fps() const override { return measured_fps_; }
    void set_refresh_period(double s) override { period_s_ = s; }
    void reset_stats() override { missed_ = 0; }

private:
    static constexpr int kSlots = 4;  // upload buffers in rotation (the app has up to 2 frames in flight)
    struct Slot {
        UploadImage img, orig;
    };
    void create_target();
    void destroy_target();
    void finish_capture(bool wait);

    gpu::VulkanContext& vk_;
    gpu::CudaContext& cuda_;
    CUstream stream_ = nullptr;  // own stream (the render-ahead worker keeps the pipeline's busy)
    pipeline::Size window_;
    double latency_override_s_ = 0;
    VkCommandBuffer cmd_ = VK_NULL_HANDLE;
    VkImage target_ = VK_NULL_HANDLE;
    VkDeviceMemory target_mem_ = VK_NULL_HANDLE;
    VkImageView target_view_ = VK_NULL_HANDLE;
    std::unique_ptr<SubtitleLayer> subtitle_layer_;  // created with the first subtitles
    std::array<Slot, kSlots> slots_;
    uint64_t frame_ = 0;
    pipeline::Rect video_rect_;

    // Capture: copied in frame cap_frame_, read once the app has finished that frame.
    std::string capture_path_, cap_pending_path_;
    VkBuffer cap_buf_ = VK_NULL_HANDLE;
    VkDeviceMemory cap_mem_ = VK_NULL_HANDLE;
    uint64_t cap_frame_ = 0;

    double period_s_ = 1.0 / 60;
    double last_s_ = -1, settle_until_s_ = 0;
    uint64_t missed_ = 0;
    double measured_fps_ = 0;
    double fps_window_start_ = -1;
    int fps_count_ = 0;
};

} // namespace nitid::output
