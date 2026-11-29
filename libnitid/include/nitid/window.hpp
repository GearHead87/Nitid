#pragma once

#include <vulkan/vulkan.h>

#include <cstdint>
#include <functional>

namespace nitid {

// How the engine shows frames in an app's window. The app owns the window (SDL, Qt, ...); the engine
// owns the Vulkan instance, so it asks the app to create the surface for it.
struct WindowTarget {
    std::function<VkSurfaceKHR(VkInstance)> create_surface;  // return VK_NULL_HANDLE on failure
    std::uint32_t width = 0;   // drawable size in pixels
    std::uint32_t height = 0;
    double refresh_hz = 60;    // refresh rate of the display the window is on (used for pacing)
};

// Texture output (0.9): for an app whose UI toolkit owns the window's swapchain (e.g. Qt Quick on the engine's
// Vulkan device, see Engine::vulkan_device()). The engine draws the window picture (video letterboxed on black,
// compare view) into an image; the app samples it and presents.
struct TextureTarget {
    std::uint32_t width = 0;   // the picture's size in pixels (the area the video is shown in)
    std::uint32_t height = 0;
    double refresh_hz = 60;    // refresh rate of the display (used for pacing)
    double display_latency_s = 0;  // how long after rendering a frame reaches the screen (A/V sync); 0 = 3 refreshes
};

// The image texture output draws into. The same image every frame until the target is resized.
struct TextureImage {
    VkImage image = VK_NULL_HANDLE;
    VkFormat format = VK_FORMAT_R8G8B8A8_UNORM;
    VkImageLayout layout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;  // between frames
    std::uint32_t width = 0, height = 0;
};

// The engine's Vulkan objects, for an app that draws its own overlay (e.g. Dear ImGui's Vulkan backend) or that
// renders with them (texture output). Valid after Engine::attach_window() / attach_texture_output(). The queue is
// the render thread's (the engine presents on it with a window); use it from the render thread only.
struct VulkanDevice {
    std::uint32_t api_version = 0;
    VkInstance instance = VK_NULL_HANDLE;
    VkPhysicalDevice physical_device = VK_NULL_HANDLE;
    VkDevice device = VK_NULL_HANDLE;
    std::uint32_t queue_family = 0;
    std::uint32_t queue_index = 0;  // the queue's index in its family
    VkQueue queue = VK_NULL_HANDLE;
    VkFormat window_format = VK_FORMAT_UNDEFINED;  // swapchain image format (for the overlay's pipeline)
    std::uint32_t window_image_count = 0;
};

// Called while recording each window frame, after the video is drawn, inside vkCmdBeginRendering on the window
// image (dynamic rendering, load = keep the video, one colour attachment of VulkanDevice::window_format).
struct OverlayFrame {
    VkCommandBuffer cmd = VK_NULL_HANDLE;
    std::uint32_t width = 0, height = 0;
};
using OverlayCallback = std::function<void(const OverlayFrame&)>;

} // namespace nitid
