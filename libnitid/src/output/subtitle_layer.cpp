#include "output/subtitle_layer.hpp"

#include "gpu/vk_check.hpp"
#include "gpu/vulkan_context.hpp"
#include "output/video_blit.hpp"

#include <algorithm>
#include <cstring>

namespace nitid::output {

namespace {

const uint32_t kVert[] =
#include "output/shaders/subtitle.vert.spv.inc"
    ;
const uint32_t kFrag[] =
#include "output/shaders/subtitle.frag.spv.inc"
    ;

struct Push {
    float rect[4];     // x0, y0, x1, y1 in clip space
    int32_t origin[2]; // the rectangle's top-left pixel
};

} // namespace

SubtitleLayer::SubtitleLayer(gpu::VulkanContext& vk, int slots) : vk_(vk), slots_(size_t(slots))
{
    VkSamplerCreateInfo sci{VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO};
    sci.magFilter = sci.minFilter = VK_FILTER_NEAREST;
    sci.addressModeU = sci.addressModeV = sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    NITID_VK(vkCreateSampler(vk_.device, &sci, nullptr, &sampler_));

    VkDescriptorSetLayoutBinding b{0, VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 1, VK_SHADER_STAGE_FRAGMENT_BIT, nullptr};
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.bindingCount = 1;
    dl.pBindings = &b;
    NITID_VK(vkCreateDescriptorSetLayout(vk_.device, &dl, nullptr, &set_layout_));

    VkDescriptorPoolSize ps{VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, uint32_t(slots)};
    VkDescriptorPoolCreateInfo dp{VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO};
    dp.maxSets = uint32_t(slots);
    dp.poolSizeCount = 1;
    dp.pPoolSizes = &ps;
    NITID_VK(vkCreateDescriptorPool(vk_.device, &dp, nullptr, &pool_));
    std::vector<VkDescriptorSetLayout> layouts(size_t(slots), set_layout_);
    std::vector<VkDescriptorSet> sets(static_cast<size_t>(slots), VK_NULL_HANDLE);
    VkDescriptorSetAllocateInfo ai{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO};
    ai.descriptorPool = pool_;
    ai.descriptorSetCount = uint32_t(slots);
    ai.pSetLayouts = layouts.data();
    NITID_VK(vkAllocateDescriptorSets(vk_.device, &ai, sets.data()));
    for (size_t i = 0; i < slots_.size(); ++i) slots_[i].set = sets[i];

    VkPushConstantRange pr{VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof(Push)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &set_layout_;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &pr;
    NITID_VK(vkCreatePipelineLayout(vk_.device, &pl, nullptr, &layout_));

    auto module = [&](const uint32_t* code, size_t bytes) {
        VkShaderModuleCreateInfo mi{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
        mi.codeSize = bytes;
        mi.pCode = code;
        VkShaderModule m = VK_NULL_HANDLE;
        NITID_VK(vkCreateShaderModule(vk_.device, &mi, nullptr, &m));
        return m;
    };
    vert_ = module(kVert, sizeof kVert);
    frag_ = module(kFrag, sizeof kFrag);
}

SubtitleLayer::~SubtitleLayer()
{
    for (auto& s : slots_) free_slot(s);
    for (auto& [f, p] : pipelines_) vkDestroyPipeline(vk_.device, p, nullptr);
    vkDestroyShaderModule(vk_.device, vert_, nullptr);
    vkDestroyShaderModule(vk_.device, frag_, nullptr);
    vkDestroyPipelineLayout(vk_.device, layout_, nullptr);
    vkDestroyDescriptorPool(vk_.device, pool_, nullptr);
    vkDestroyDescriptorSetLayout(vk_.device, set_layout_, nullptr);
    vkDestroySampler(vk_.device, sampler_, nullptr);
}

void SubtitleLayer::free_slot(Slot& s)
{
    if (s.view) vkDestroyImageView(vk_.device, s.view, nullptr);
    if (s.image) vkDestroyImage(vk_.device, s.image, nullptr);
    if (s.image_mem) vkFreeMemory(vk_.device, s.image_mem, nullptr);
    if (s.staging) vkDestroyBuffer(vk_.device, s.staging, nullptr);
    if (s.staging_mem) vkFreeMemory(vk_.device, s.staging_mem, nullptr);
    s.view = VK_NULL_HANDLE, s.image = VK_NULL_HANDLE, s.image_mem = VK_NULL_HANDLE;
    s.staging = VK_NULL_HANDLE, s.staging_mem = VK_NULL_HANDLE, s.mapped = nullptr;
    s.staging_size = 0, s.cap_w = s.cap_h = 0;
    s.version = UINT64_MAX;
}

bool SubtitleLayer::upload(VkCommandBuffer cb, int slot, const subs::Image* image)
{
    Slot& s = slots_[size_t(slot)];
    if (!image || image->empty()) {
        s.w = s.h = 0;
        return false;
    }
    if (s.version == image->version) return true;  // this slot already has it (the slot's last use has finished)
    const uint32_t w = uint32_t(image->w), h = uint32_t(image->h);
    const VkDeviceSize bytes = VkDeviceSize(w) * h * 4;
    if (bytes > s.staging_size) {
        if (s.staging) vkDestroyBuffer(vk_.device, s.staging, nullptr), vkFreeMemory(vk_.device, s.staging_mem, nullptr);
        s.staging_size = std::max<VkDeviceSize>(bytes, VkDeviceSize(1) << 20);
        VkBufferCreateInfo bci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
        bci.size = s.staging_size;
        bci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
        NITID_VK(vkCreateBuffer(vk_.device, &bci, nullptr, &s.staging));
        VkMemoryRequirements r;
        vkGetBufferMemoryRequirements(vk_.device, s.staging, &r);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = r.size;
        ai.memoryTypeIndex = vk_.memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
        NITID_VK(vkAllocateMemory(vk_.device, &ai, nullptr, &s.staging_mem));
        NITID_VK(vkBindBufferMemory(vk_.device, s.staging, s.staging_mem, 0));
        NITID_VK(vkMapMemory(vk_.device, s.staging_mem, 0, VK_WHOLE_SIZE, 0, &s.mapped));
    }
    if (w > s.cap_w || h > s.cap_h) {
        if (s.view) vkDestroyImageView(vk_.device, s.view, nullptr);
        if (s.image) vkDestroyImage(vk_.device, s.image, nullptr);
        if (s.image_mem) vkFreeMemory(vk_.device, s.image_mem, nullptr);
        s.cap_w = std::max(s.cap_w, (w + 255) & ~255u);
        s.cap_h = std::max(s.cap_h, (h + 63) & ~63u);
        VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
        ci.imageType = VK_IMAGE_TYPE_2D;
        ci.format = VK_FORMAT_R8G8B8A8_UNORM;
        ci.extent = {s.cap_w, s.cap_h, 1};
        ci.mipLevels = 1;
        ci.arrayLayers = 1;
        ci.samples = VK_SAMPLE_COUNT_1_BIT;
        ci.tiling = VK_IMAGE_TILING_OPTIMAL;
        ci.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
        NITID_VK(vkCreateImage(vk_.device, &ci, nullptr, &s.image));
        VkMemoryRequirements r;
        vkGetImageMemoryRequirements(vk_.device, s.image, &r);
        VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
        ai.allocationSize = r.size;
        ai.memoryTypeIndex = vk_.memory_type(r.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
        NITID_VK(vkAllocateMemory(vk_.device, &ai, nullptr, &s.image_mem));
        NITID_VK(vkBindImageMemory(vk_.device, s.image, s.image_mem, 0));
        VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
        vi.image = s.image;
        vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
        vi.format = VK_FORMAT_R8G8B8A8_UNORM;
        vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
        NITID_VK(vkCreateImageView(vk_.device, &vi, nullptr, &s.view));
        VkDescriptorImageInfo di{sampler_, s.view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
        VkWriteDescriptorSet wd{VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET};
        wd.dstSet = s.set;
        wd.descriptorCount = 1;
        wd.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
        wd.pImageInfo = &di;
        vkUpdateDescriptorSets(vk_.device, 1, &wd, 0, nullptr);
    }
    std::memcpy(s.mapped, image->rgba.data(), size_t(bytes));
    const auto T = VK_PIPELINE_STAGE_TRANSFER_BIT, F = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    image_barrier(cb, s.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 0, VK_ACCESS_TRANSFER_WRITE_BIT,
                  VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, T);
    VkBufferImageCopy c{};
    c.bufferRowLength = w;
    c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
    c.imageExtent = {w, h, 1};
    vkCmdCopyBufferToImage(cb, s.staging, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &c);
    image_barrier(cb, s.image, VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL,
                  VK_ACCESS_TRANSFER_WRITE_BIT, VK_ACCESS_SHADER_READ_BIT, T, F);
    s.version = image->version;
    s.x = image->x, s.y = image->y, s.w = image->w, s.h = image->h;
    return true;
}

VkPipeline SubtitleLayer::pipeline_for(VkFormat format)
{
    if (auto it = pipelines_.find(format); it != pipelines_.end()) return it->second;
    VkPipelineShaderStageCreateInfo st[2]{};
    st[0] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_VERTEX_BIT, vert_, "main", nullptr};
    st[1] = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO, nullptr, 0, VK_SHADER_STAGE_FRAGMENT_BIT, frag_, "main", nullptr};
    VkPipelineVertexInputStateCreateInfo vin{VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO};
    VkPipelineInputAssemblyStateCreateInfo ia{VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO};
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_STRIP;
    VkPipelineViewportStateCreateInfo vp{VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO};
    vp.viewportCount = vp.scissorCount = 1;
    VkPipelineRasterizationStateCreateInfo rs{VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO};
    rs.polygonMode = VK_POLYGON_MODE_FILL;
    rs.cullMode = VK_CULL_MODE_NONE;
    rs.lineWidth = 1;
    VkPipelineMultisampleStateCreateInfo ms{VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO};
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;
    VkPipelineColorBlendAttachmentState ba{};
    ba.blendEnable = VK_TRUE;
    ba.srcColorBlendFactor = ba.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    ba.dstColorBlendFactor = ba.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    ba.colorBlendOp = ba.alphaBlendOp = VK_BLEND_OP_ADD;
    ba.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT | VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    VkPipelineColorBlendStateCreateInfo cb{VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO};
    cb.attachmentCount = 1;
    cb.pAttachments = &ba;
    VkDynamicState dyn[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
    VkPipelineDynamicStateCreateInfo ds{VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO};
    ds.dynamicStateCount = 2;
    ds.pDynamicStates = dyn;
    VkPipelineRenderingCreateInfo ri{VK_STRUCTURE_TYPE_PIPELINE_RENDERING_CREATE_INFO};
    ri.colorAttachmentCount = 1;
    ri.pColorAttachmentFormats = &format;
    VkGraphicsPipelineCreateInfo gp{VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO};
    gp.pNext = &ri;
    gp.stageCount = 2;
    gp.pStages = st;
    gp.pVertexInputState = &vin;
    gp.pInputAssemblyState = &ia;
    gp.pViewportState = &vp;
    gp.pRasterizationState = &rs;
    gp.pMultisampleState = &ms;
    gp.pColorBlendState = &cb;
    gp.pDynamicState = &ds;
    gp.layout = layout_;
    VkPipeline p = VK_NULL_HANDLE;
    NITID_VK(vkCreateGraphicsPipelines(vk_.device, VK_NULL_HANDLE, 1, &gp, nullptr, &p));
    pipelines_[format] = p;
    return p;
}

void SubtitleLayer::draw(VkCommandBuffer cb, int slot, VkFormat format, VkExtent2D extent)
{
    const Slot& s = slots_[size_t(slot)];
    if (s.w <= 0 || s.h <= 0 || !s.image || !extent.width || !extent.height) return;
    VkViewport vp{0, 0, float(extent.width), float(extent.height), 0, 1};
    VkRect2D sc{{0, 0}, extent};
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_for(format));
    vkCmdSetViewport(cb, 0, 1, &vp);
    vkCmdSetScissor(cb, 0, 1, &sc);
    vkCmdBindDescriptorSets(cb, VK_PIPELINE_BIND_POINT_GRAPHICS, layout_, 0, 1, &s.set, 0, nullptr);
    Push p{};
    p.rect[0] = 2.0f * s.x / extent.width - 1.0f;
    p.rect[1] = 2.0f * s.y / extent.height - 1.0f;
    p.rect[2] = 2.0f * (s.x + s.w) / extent.width - 1.0f;
    p.rect[3] = 2.0f * (s.y + s.h) / extent.height - 1.0f;
    p.origin[0] = s.x;
    p.origin[1] = s.y;
    vkCmdPushConstants(cb, layout_, VK_SHADER_STAGE_VERTEX_BIT | VK_SHADER_STAGE_FRAGMENT_BIT, 0, sizeof p, &p);
    vkCmdDraw(cb, 4, 1, 0, 0);
}

} // namespace nitid::output
