#include "output/video_blit.hpp"

#include "core/log.hpp"
#include "gpu/vk_check.hpp"
#include "gpu/vulkan_context.hpp"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <vector>

namespace nitid::output {

void ensure_upload_image(gpu::VulkanContext& vk, UploadImage& i, pipeline::Size size)
{
    if (i.size == size && i.image) return;
    free_upload_image(vk, i);
    i.buffer = std::make_unique<gpu::SharedBuffer>(vk, VkDeviceSize(size.w) * size.h * 4);
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent = {size.w, size.h, 1};
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT;
    NITID_VK(vkCreateImage(vk.device, &ci, nullptr, &i.image));
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(vk.device, i.image, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = r.size;
    ai.memoryTypeIndex = vk.memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    NITID_VK(vkAllocateMemory(vk.device, &ai, nullptr, &i.memory));
    NITID_VK(vkBindImageMemory(vk.device, i.image, i.memory, 0));
    i.size = size;
}

void free_upload_image(gpu::VulkanContext& vk, UploadImage& i)
{
    if (i.image) vkDestroyImage(vk.device, i.image, nullptr);
    if (i.memory) vkFreeMemory(vk.device, i.memory, nullptr);
    i.image = VK_NULL_HANDLE;
    i.memory = VK_NULL_HANDLE;
    i.buffer.reset();
    i.size = {};
}

void image_barrier(VkCommandBuffer cb, VkImage img, VkImageLayout from, VkImageLayout to, VkAccessFlags src_access,
                   VkAccessFlags dst_access, VkPipelineStageFlags src_stage, VkPipelineStageFlags dst_stage)
{
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = src_access;
    b.dstAccessMask = dst_access;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = img;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, src_stage, dst_stage, 0, 0, nullptr, 0, nullptr, 1, &b);
}

std::optional<pipeline::Rect> record_video(VkCommandBuffer cb, VkImage target, pipeline::Size extent, UploadImage* img,
                                           UploadImage* orig, float split)
{
    const auto T = VK_PIPELINE_STAGE_TRANSFER_BIT;
    VkClearColorValue black{{0, 0, 0, 1}};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, &black, 1, &range);
    if (!img) return std::nullopt;
    auto upload = [&](UploadImage& im) {
        image_barrier(cb, im.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0,
                      VK_ACCESS_TRANSFER_WRITE_BIT, T, T);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {im.size.w, im.size.h, 1};
        vkCmdCopyBufferToImage(cb, im.buffer->buffer(), im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
        image_barrier(cb, im.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL,
                      VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_READ_BIT, T, T);
    };
    upload(*img);
    if (orig) upload(*orig);
    image_barrier(cb, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, T, T);  // clear before blit
    pipeline::Rect r = pipeline::centre(pipeline::fit(img->size, extent), extent);
    // Blit the part [u0, u1) (fractions of the width) of an image onto the same part of the picture rectangle.
    auto blit_part = [&](const UploadImage& im, float u0, float u1) {
        const int32_t sx0 = int32_t(std::lround(u0 * im.size.w)), sx1 = int32_t(std::lround(u1 * im.size.w));
        const int32_t dx0 = r.x + int32_t(std::lround(u0 * r.w)), dx1 = r.x + int32_t(std::lround(u1 * r.w));
        if (sx1 <= sx0 || dx1 <= dx0) return;
        VkImageBlit blit{};
        blit.srcSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.srcOffsets[0] = {sx0, 0, 0};
        blit.srcOffsets[1] = {sx1, int32_t(im.size.h), 1};
        blit.dstSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        blit.dstOffsets[0] = {dx0, r.y, 0};
        blit.dstOffsets[1] = {dx1, r.y + int32_t(r.h), 1};
        VkFilter filter = (r.w == im.size.w && r.h == im.size.h) ? VK_FILTER_NEAREST : VK_FILTER_LINEAR;
        vkCmdBlitImage(cb, im.image, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, target, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1,
                       &blit, filter);
    };
    if (orig) {
        const float u = std::clamp(split, 0.0f, 1.0f);
        blit_part(*orig, 0.0f, u);  // the original, plainly scaled (what a normal player shows)
        blit_part(*img, u, 1.0f);   // Nitid's picture
    } else {
        blit_part(*img, 0.0f, 1.0f);
    }
    return r;
}

void write_ppm(const std::string& path, const uint8_t* px, uint32_t w, uint32_t h, bool bgra)
{
    std::vector<uint8_t> rgb(size_t(w) * h * 3);
    for (size_t i = 0; i < size_t(w) * h; ++i) {
        rgb[i * 3 + 0] = px[i * 4 + (bgra ? 2 : 0)];
        rgb[i * 3 + 1] = px[i * 4 + 1];
        rgb[i * 3 + 2] = px[i * 4 + (bgra ? 0 : 2)];
    }
    if (FILE* f = std::fopen(path.c_str(), "wb")) {
        std::fprintf(f, "P6 %u %u 255\n", w, h);
        std::fwrite(rgb.data(), 1, rgb.size(), f);
        std::fclose(f);
        log::info("saved window image {}x{} to {}", w, h, path);
    } else {
        log::error("cannot write {}", path);
    }
}

} // namespace nitid::output
