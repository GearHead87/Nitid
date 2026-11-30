#include "output/texture_presenter.hpp"

#include "core/check.hpp"
#include "core/log.hpp"
#include "gpu/cuda_context.hpp"
#include "gpu/vk_check.hpp"
#include "gpu/vulkan_context.hpp"

#include <algorithm>
#include <chrono>

namespace nitid::output {

namespace {

double now_s()
{
    return std::chrono::duration<double>(std::chrono::steady_clock::now().time_since_epoch()).count();
}

double ms_since(double t0) { return (now_s() - t0) * 1000; }

} // namespace

TexturePresenter::TexturePresenter(gpu::VulkanContext& vk, gpu::CudaContext& cuda, pipeline::Size window, double display_latency_s)
    : vk_(vk), cuda_(cuda), window_(window), latency_override_s_(display_latency_s)
{
    int least = 0, greatest = 0;
    NITID_CU(cuCtxGetStreamPriorityRange(&least, &greatest));
    NITID_CU(cuStreamCreateWithPriority(&stream_, CU_STREAM_NON_BLOCKING, greatest));
    create_target();
}

TexturePresenter::~TexturePresenter()
{
    vkDeviceWaitIdle(vk_.device);
    cuStreamSynchronize(stream_);
    finish_capture(true);
    destroy_target();
    for (auto& s : slots_) {
        free_upload_image(vk_, s.img);
        free_upload_image(vk_, s.orig);
    }
    subtitle_layer_.reset();
    cuStreamDestroy(stream_);
}

void TexturePresenter::create_target()
{
    const uint32_t w = std::max(1u, window_.w), h = std::max(1u, window_.h);
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = VK_FORMAT_R8G8B8A8_UNORM;
    ci.extent = {w, h, 1};
    ci.mipLevels = 1;
    ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.tiling = VK_IMAGE_TILING_OPTIMAL;
    ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT | VK_IMAGE_USAGE_SAMPLED_BIT |
               VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;  // (subtitles are drawn into it)
    NITID_VK(vkCreateImage(vk_.device, &ci, nullptr, &target_));
    VkMemoryRequirements r;
    vkGetImageMemoryRequirements(vk_.device, target_, &r);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = r.size;
    ai.memoryTypeIndex = vk_.memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    NITID_VK(vkAllocateMemory(vk_.device, &ai, nullptr, &target_mem_));
    NITID_VK(vkBindImageMemory(vk_.device, target_, target_mem_, 0));
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = target_;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = VK_FORMAT_R8G8B8A8_UNORM;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    NITID_VK(vkCreateImageView(vk_.device, &vi, nullptr, &target_view_));
    // Black and ready to sample, so the app can show it before the first frame.
    VkCommandBuffer cb = vk_.begin_once();
    image_barrier(cb, target_, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT);
    record_video(cb, target_, {w, h}, nullptr, nullptr, 0.5f);
    image_barrier(cb, target_, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
                  VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    vk_.submit_once(cb);
    settle_until_s_ = now_s() + 0.5;
    last_s_ = -1;
    log::debug("texture output {}x{}", w, h);
}

void TexturePresenter::destroy_target()
{
    if (target_view_) vkDestroyImageView(vk_.device, target_view_, nullptr);
    target_view_ = VK_NULL_HANDLE;
    if (target_) vkDestroyImage(vk_.device, target_, nullptr);
    if (target_mem_) vkFreeMemory(vk_.device, target_mem_, nullptr);
    target_ = VK_NULL_HANDLE;
    target_mem_ = VK_NULL_HANDLE;
}

void TexturePresenter::resize(pipeline::Size window)
{
    if (window == window_) return;
    vkDeviceWaitIdle(vk_.device);  // the app may still be sampling the old image
    finish_capture(true);
    destroy_target();
    window_ = window;
    create_target();
}

void TexturePresenter::finish_capture(bool wait)
{
    if (!cap_buf_) return;
    if (!wait && frame_ < cap_frame_ + kSlots) return;  // the app's frame may still be on the GPU
    if (wait) vkDeviceWaitIdle(vk_.device);
    void* map = nullptr;
    NITID_VK(vkMapMemory(vk_.device, cap_mem_, 0, VK_WHOLE_SIZE, 0, &map));
    write_ppm(cap_pending_path_, static_cast<const uint8_t*>(map), std::max(1u, window_.w), std::max(1u, window_.h), false);
    vkUnmapMemory(vk_.device, cap_mem_);
    vkDestroyBuffer(vk_.device, cap_buf_, nullptr);
    vkFreeMemory(vk_.device, cap_mem_, nullptr);
    cap_buf_ = VK_NULL_HANDLE;
    cap_mem_ = VK_NULL_HANDLE;
    cap_pending_path_.clear();
}

double TexturePresenter::present(CUdeviceptr frame, pipeline::Size size, CUdeviceptr orig, pipeline::Size orig_size, float split)
{
    if (!cmd_) fail("texture output: render with Engine::render_texture_frame()");
    finish_capture(false);
    Slot& s = slots_[frame_ % kSlots];

    // CUDA: copy the pipeline frame into this slot's shared buffer, finished before the GPU commands run.
    double copy_ms = 0;
    const bool has_frame = frame && size.w && size.h;
    const bool has_orig = has_frame && orig && orig_size.w && orig_size.h;
    if (has_frame) {
        ensure_upload_image(vk_, s.img, size);
        if (has_orig) ensure_upload_image(vk_, s.orig, orig_size);
        const double t0 = now_s();
        NITID_CU(cuMemcpyDtoDAsync(s.img.buffer->ptr(), frame, size_t(size.w) * size.h * 4, stream_));
        if (has_orig) NITID_CU(cuMemcpyDtoDAsync(s.orig.buffer->ptr(), orig, size_t(orig_size.w) * orig_size.h * 4, stream_));
        NITID_CU(cuStreamSynchronize(stream_));
        copy_ms = ms_since(t0);
    }

    // Vulkan, in the app's command buffer: the window picture into the target, then back to shader-readable.
    const uint32_t w = std::max(1u, window_.w), h = std::max(1u, window_.h);
    const auto T = VK_PIPELINE_STAGE_TRANSFER_BIT;
    image_barrier(cmd_, target_, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL,
                  VK_ACCESS_SHADER_READ_BIT, VK_ACCESS_TRANSFER_WRITE_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | T, T);
    if (auto r = record_video(cmd_, target_, {w, h}, has_frame ? &s.img : nullptr, has_orig ? &s.orig : nullptr, split))
        video_rect_ = *r;
    VkImageLayout last = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
    VkAccessFlags last_access = VK_ACCESS_TRANSFER_WRITE_BIT;
    VkPipelineStageFlags last_stage = T;
    // Subtitles over the picture.
    if (subtitles_) {
        if (!subtitle_layer_) subtitle_layer_ = std::make_unique<SubtitleLayer>(vk_, kSlots);
        const int slot = int(frame_ % kSlots);
        if (subtitle_layer_->upload(cmd_, slot, subtitles_)) {
            const auto C = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
            image_barrier(cmd_, target_, last, VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL, last_access,
                          VK_ACCESS_COLOR_ATTACHMENT_READ_BIT | VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT, T, C);
            VkRenderingAttachmentInfo att{VK_STRUCTURE_TYPE_RENDERING_ATTACHMENT_INFO};
            att.imageView = target_view_;
            att.imageLayout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            att.loadOp = VK_ATTACHMENT_LOAD_OP_LOAD;
            att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
            VkRenderingInfo ri{VK_STRUCTURE_TYPE_RENDERING_INFO};
            ri.renderArea = {{0, 0}, {w, h}};
            ri.layerCount = 1;
            ri.colorAttachmentCount = 1;
            ri.pColorAttachments = &att;
            vkCmdBeginRendering(cmd_, &ri);
            subtitle_layer_->draw(cmd_, slot, VK_FORMAT_R8G8B8A8_UNORM, {w, h});
            vkCmdEndRendering(cmd_);
            last = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
            last_access = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
            last_stage = C;
        }
    }
    if (!capture_path_.empty() && !cap_buf_) {
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = VkDeviceSize(w) * h * 4;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_DST_BIT;
        NITID_VK(vkCreateBuffer(vk_.device, &bci, nullptr, &cap_buf_));
        VkMemoryRequirements r;
        vkGetBufferMemoryRequirements(vk_.device, cap_buf_, &r);
        VkMemoryAllocateInfo mai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        mai.allocationSize = r.size;
        mai.memoryTypeIndex = vk_.memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        NITID_VK(vkAllocateMemory(vk_.device, &mai, nullptr, &cap_mem_));
        NITID_VK(vkBindBufferMemory(vk_.device, cap_buf_, cap_mem_, 0));
        image_barrier(cmd_, target_, last, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, last_access, VK_ACCESS_TRANSFER_READ_BIT, last_stage, T);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {w, h, 1};
        vkCmdCopyImageToBuffer(cmd_, target_, VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL, cap_buf_, 1, &c);
        last = VK_IMAGE_LAYOUT_TRANSFER_SRC_OPTIMAL;
        last_access = VK_ACCESS_TRANSFER_READ_BIT;
        last_stage = T;
        cap_pending_path_ = capture_path_;
        cap_frame_ = frame_;
        capture_path_.clear();
    }
    image_barrier(cmd_, target_, last, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL, last_access, VK_ACCESS_SHADER_READ_BIT,
                  last_stage, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT);
    ++frame_;

    // Timing: the app's render loop is paced by its swapchain, so the gaps between calls are the display's.
    const double t = now_s();
    if (last_s_ > 0 && t >= settle_until_s_ && t - last_s_ > 1.5 * period_s_) ++missed_;
    last_s_ = t;
    if (fps_window_start_ < 0) fps_window_start_ = t;
    ++fps_count_;
    if (t - fps_window_start_ >= 1.0) {
        measured_fps_ = fps_count_ / (t - fps_window_start_);
        fps_window_start_ = t;
        fps_count_ = 0;
    }
    return copy_ms;
}

double TexturePresenter::display_latency_s() const
{
    return latency_override_s_ > 0 ? latency_override_s_ : 3 * period_s_;
}

} // namespace nitid::output
