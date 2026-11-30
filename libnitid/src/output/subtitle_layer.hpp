#pragma once

// Subtitles over the window picture, shared by the presenters: the renderer's premultiplied RGBA image is copied
// into a per-slot image (only when it changed), then drawn as one rectangle with alpha blending inside the
// presenter's dynamic rendering pass, after the video and before the app's overlay. One pixel of the image is one
// window pixel (libass drew it at the window's size).
#include "subtitles/subtitle_renderer.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <map>
#include <vector>

namespace nitid::gpu {
class VulkanContext;
}

namespace nitid::output {

class SubtitleLayer {
public:
    // slots: as many as the presenter keeps frames in flight (each has its own copy).
    SubtitleLayer(gpu::VulkanContext& vk, int slots);
    ~SubtitleLayer();
    SubtitleLayer(const SubtitleLayer&) = delete;
    SubtitleLayer& operator=(const SubtitleLayer&) = delete;

    // Outside a render pass: brings the slot's copy up to date. Returns whether there is something to draw.
    bool upload(VkCommandBuffer cb, int slot, const subs::Image* image);
    // Inside dynamic rendering on a `format` target of `extent` pixels.
    void draw(VkCommandBuffer cb, int slot, VkFormat format, VkExtent2D extent);

private:
    struct Slot {
        VkBuffer staging = VK_NULL_HANDLE;
        VkDeviceMemory staging_mem = VK_NULL_HANDLE;
        void* mapped = nullptr;
        VkDeviceSize staging_size = 0;
        VkImage image = VK_NULL_HANDLE;
        VkDeviceMemory image_mem = VK_NULL_HANDLE;
        VkImageView view = VK_NULL_HANDLE;
        uint32_t cap_w = 0, cap_h = 0;
        VkDescriptorSet set = VK_NULL_HANDLE;
        uint64_t version = UINT64_MAX;
        int x = 0, y = 0, w = 0, h = 0;
    };
    VkPipeline pipeline_for(VkFormat format);
    void free_slot(Slot& s);

    gpu::VulkanContext& vk_;
    std::vector<Slot> slots_;
    VkSampler sampler_ = VK_NULL_HANDLE;
    VkDescriptorSetLayout set_layout_ = VK_NULL_HANDLE;
    VkDescriptorPool pool_ = VK_NULL_HANDLE;
    VkPipelineLayout layout_ = VK_NULL_HANDLE;
    VkShaderModule vert_ = VK_NULL_HANDLE, frag_ = VK_NULL_HANDLE;
    std::map<VkFormat, VkPipeline> pipelines_;
};

} // namespace nitid::output
