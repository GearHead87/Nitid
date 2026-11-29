#pragma once

// The video part of a window picture, shared by the presenters: CUDA frames go into buffers shared with Vulkan,
// get copied into images, and are blitted (scaled, letterboxed, compare split) onto a black-cleared target.
#include "gpu/interop.hpp"
#include "pipeline/frame_layout.hpp"

#include <vulkan/vulkan.h>

#include <memory>
#include <optional>
#include <string>

namespace nitid::output {

// A frame on its way to the window: CUDA writes `buffer`, Vulkan copies it into `image` (blit source).
struct UploadImage {
    std::unique_ptr<gpu::SharedBuffer> buffer;
    VkImage image = VK_NULL_HANDLE;
    VkDeviceMemory memory = VK_NULL_HANDLE;
    pipeline::Size size;
};
void ensure_upload_image(gpu::VulkanContext& vk, UploadImage& i, pipeline::Size size);
void free_upload_image(gpu::VulkanContext& vk, UploadImage& i);

void image_barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags src_access,
                   VkAccessFlags dst_access, VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage);

// Records the window picture into `target` (in TRANSFER_DST_OPTIMAL, `extent` pixels; it stays in that layout):
// cleared black, then `img` (if any; and `orig` on the left of `split` in compare mode) uploaded from its buffer and
// blitted into the letterboxed picture rectangle. Returns that rectangle when there was a frame.
std::optional<pipeline::Rect> record_video(VkCommandBuffer cb, VkImage target, pipeline::Size extent, UploadImage* img,
                                           UploadImage* orig, float split);

// Saves 8-bit RGBA (or BGRA) pixels as a binary PPM.
void write_ppm(const std::string& path, const uint8_t* px, uint32_t w, uint32_t h, bool bgra);

} // namespace nitid::output
