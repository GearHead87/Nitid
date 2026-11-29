// nitid-dlss5-helper.exe: runs DLSS Neural Rendering ("DLSS 5") for Nitid, under Proton (see protocol.h).
//
//   nitid-dlss5-helper.exe <shared file> <nvngx_dlssnr.dll> <data dir>
//
// Windows paths (Z:\... for Linux paths under Proton). The helper maps the shared file, creates a Vulkan device on
// the NVIDIA GPU, loads its caller module (nvngx.dll, next to this program) and through it nvngx_dlssnr.dll, then
// serves requests until Nitid sets `quit` or goes away.
#include <windows.h>
#define VK_USE_PLATFORM_WIN32_KHR  // (before caller.h includes vulkan.h)
#include "caller.h"
#include "protocol.h"

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

NitidDlss5Shared* g_sh;

void status(const char* fmt, auto... a)
{
    char buf[512];
    std::snprintf(buf, sizeof buf, fmt, a...);
    std::fprintf(stderr, "nitid-dlss5-helper: %s\n", buf);
    if (g_sh) std::snprintf(g_sh->message, sizeof g_sh->message, "%s", buf);
}
[[noreturn]] void fail(const char* fmt, auto... a)
{
    status(fmt, a...);
    if (g_sh) {
        MemoryBarrier();
        g_sh->state = NITID_DLSS5_FAILED;
    }
    std::exit(1);
}

// ---- Vulkan (vulkan-1.dll: winevulkan under Proton) ------------------------------------------------------------
#define VK_FUNCS(X)                                                                                                    \
    X(vkEnumeratePhysicalDevices) X(vkGetPhysicalDeviceProperties) X(vkGetPhysicalDeviceQueueFamilyProperties)          \
    X(vkEnumerateDeviceExtensionProperties) X(vkGetPhysicalDeviceFeatures2) X(vkCreateDevice) X(vkGetDeviceProcAddr)   \
    X(vkGetPhysicalDeviceMemoryProperties)
#define DEV_FUNCS(X)                                                                                                   \
    X(vkGetDeviceQueue) X(vkCreateCommandPool) X(vkAllocateCommandBuffers) X(vkBeginCommandBuffer)                     \
    X(vkEndCommandBuffer) X(vkQueueSubmit) X(vkCreateFence) X(vkWaitForFences) X(vkResetFences)                        \
    X(vkResetCommandBuffer) X(vkCreateImage) X(vkDestroyImage) X(vkGetImageMemoryRequirements) X(vkAllocateMemory)     \
    X(vkFreeMemory) X(vkBindImageMemory) X(vkCreateImageView) X(vkDestroyImageView) X(vkCreateBuffer)                  \
    X(vkGetBufferMemoryRequirements) X(vkBindBufferMemory) X(vkMapMemory) X(vkCmdPipelineBarrier)                      \
    X(vkCmdCopyBufferToImage) X(vkCmdCopyImageToBuffer) X(vkCmdClearColorImage) X(vkCreateQueryPool)                   \
    X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkDeviceWaitIdle)                       \
    X(vkCreateShaderModule) X(vkCreateDescriptorSetLayout) X(vkCreatePipelineLayout) X(vkCreateComputePipelines)       \
    X(vkCmdBindPipeline) X(vkCmdPushConstants) X(vkCmdDispatch)
#define DECL(f) PFN_##f f;
VK_FUNCS(DECL)
DEV_FUNCS(DECL)
PFN_vkGetMemoryHostPointerPropertiesEXT p_host_ptr_props;
PFN_vkCmdPushDescriptorSetKHR p_push_descriptors;

void check(VkResult r, const char* what)
{
    if (r != VK_SUCCESS) fail("%s failed (VkResult %d)", what, int(r));
}

struct Gpu {
    VkInstance inst{};
    VkPhysicalDevice pd{};
    VkDevice dev{};
    uint32_t family = 0;
    VkQueue queue{};
    VkPhysicalDeviceMemoryProperties mem{};
    float ts_period = 1;
    bool host_memory = false;
    VkDeviceSize host_align = 4096;
} g;

bool has_ext(const std::vector<VkExtensionProperties>& v, const char* name)
{
    return std::any_of(v.begin(), v.end(), [&](auto& e) { return !std::strcmp(e.extensionName, name); });
}

void make_device()
{
    HMODULE vk = LoadLibraryA("vulkan-1.dll");
    if (!vk) fail("vulkan-1.dll not found");
    auto gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(reinterpret_cast<void*>(GetProcAddress(vk, "vkGetInstanceProcAddr")));
    auto create_instance = reinterpret_cast<PFN_vkCreateInstance>(gipa(nullptr, "vkCreateInstance"));
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "nitid-dlss5-helper";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    check(create_instance(&ici, nullptr, &g.inst), "vkCreateInstance");
#define LOAD_I(f) f = reinterpret_cast<PFN_##f>(gipa(g.inst, #f));
    VK_FUNCS(LOAD_I)

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(g.inst, &n, nullptr);
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(g.inst, &n, pds.data());
    VkPhysicalDeviceProperties props{};
    for (auto pd : pds) {
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.vendorID == 0x10DE) {
            g.pd = pd;
            break;
        }
    }
    if (!g.pd) fail("no NVIDIA GPU");
    std::snprintf(g_sh->gpu_name, sizeof g_sh->gpu_name, "%s", props.deviceName);
    g.ts_period = props.limits.timestampPeriod;
    vkGetPhysicalDeviceMemoryProperties(g.pd, &g.mem);

    vkGetPhysicalDeviceQueueFamilyProperties(g.pd, &n, nullptr);
    std::vector<VkQueueFamilyProperties> fams(n);
    vkGetPhysicalDeviceQueueFamilyProperties(g.pd, &n, fams.data());
    g.family = UINT32_MAX;
    for (uint32_t i = 0; i < n && g.family == UINT32_MAX; ++i)
        if (fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) g.family = i;
    if (g.family == UINT32_MAX) fail("no graphics queue");

    vkEnumerateDeviceExtensionProperties(g.pd, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> exts(n);
    vkEnumerateDeviceExtensionProperties(g.pd, nullptr, &n, exts.data());
    // What NGX's Vulkan path needs (S11), plus the ones for sharing frames with Nitid.
    std::vector<const char*> on;
    for (const char* e : {"VK_NVX_binary_import", "VK_NVX_image_view_handle", "VK_KHR_push_descriptor",
                          "VK_KHR_buffer_device_address"}) {
        if (!has_ext(exts, e)) fail("the GPU driver lacks %s (needed by DLSS)", e);
        on.push_back(e);
    }
    if ((g.host_memory = has_ext(exts, VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME))) {
        on.push_back(VK_EXT_EXTERNAL_MEMORY_HOST_EXTENSION_NAME);
        VkPhysicalDeviceExternalMemoryHostPropertiesEXT hp{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_EXTERNAL_MEMORY_HOST_PROPERTIES_EXT};
        VkPhysicalDeviceProperties2 p2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_PROPERTIES_2, &hp};
        auto props2 = reinterpret_cast<PFN_vkGetPhysicalDeviceProperties2>(gipa(g.inst, "vkGetPhysicalDeviceProperties2"));
        props2(g.pd, &p2);
        g.host_align = hp.minImportedHostPointerAlignment;
    }

    // All core features the GPU has (NGX relies on e.g. bufferDeviceAddress, shaderInt64).
    VkPhysicalDeviceVulkan13Features f13{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_3_FEATURES};
    VkPhysicalDeviceVulkan12Features f12{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_2_FEATURES, &f13};
    VkPhysicalDeviceVulkan11Features f11{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_VULKAN_1_1_FEATURES, &f12};
    VkPhysicalDeviceFeatures2 f2{VK_STRUCTURE_TYPE_PHYSICAL_DEVICE_FEATURES_2, &f11};
    vkGetPhysicalDeviceFeatures2(g.pd, &f2);
    f12.bufferDeviceAddressCaptureReplay = VK_FALSE;
    f12.bufferDeviceAddressMultiDevice = VK_FALSE;
    float prio = 1.0f;
    VkDeviceQueueCreateInfo qci{VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO};
    qci.queueFamilyIndex = g.family;
    qci.queueCount = 1;
    qci.pQueuePriorities = &prio;
    VkDeviceCreateInfo dci{VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO, &f2};
    dci.queueCreateInfoCount = 1;
    dci.pQueueCreateInfos = &qci;
    dci.enabledExtensionCount = uint32_t(on.size());
    dci.ppEnabledExtensionNames = on.data();
    check(vkCreateDevice(g.pd, &dci, nullptr, &g.dev), "vkCreateDevice");
#define LOAD_D(f) f = reinterpret_cast<PFN_##f>(vkGetDeviceProcAddr(g.dev, #f));
    DEV_FUNCS(LOAD_D)
    p_host_ptr_props = reinterpret_cast<PFN_vkGetMemoryHostPointerPropertiesEXT>(
        vkGetDeviceProcAddr(g.dev, "vkGetMemoryHostPointerPropertiesEXT"));
    p_push_descriptors = reinterpret_cast<PFN_vkCmdPushDescriptorSetKHR>(vkGetDeviceProcAddr(g.dev, "vkCmdPushDescriptorSetKHR"));
    if (!p_push_descriptors) fail("the GPU driver lacks vkCmdPushDescriptorSetKHR");
    vkGetDeviceQueue(g.dev, g.family, 0, &g.queue);
}

uint32_t mem_type(uint32_t bits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < g.mem.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (g.mem.memoryTypes[i].propertyFlags & want) == want) return i;
    return UINT32_MAX;
}

struct Image {
    CallerImage c{};
    VkDeviceMemory mem{};
};
Image make_image(uint32_t w, uint32_t h, VkFormat fmt)
{
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = {w, h, 1};
    ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Image im;
    check(vkCreateImage(g.dev, &ci, nullptr, &im.c.image), "vkCreateImage");
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g.dev, im.c.image, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    check(vkAllocateMemory(g.dev, &ai, nullptr, &im.mem), "vkAllocateMemory (image)");
    vkBindImageMemory(g.dev, im.c.image, im.mem, 0);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im.c.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(g.dev, &vi, nullptr, &im.c.view), "vkCreateImageView");
    im.c.format = fmt;
    im.c.width = w;
    im.c.height = h;
    return im;
}
void free_image(Image& im)
{
    if (im.c.view) vkDestroyImageView(g.dev, im.c.view, nullptr);
    if (im.c.image) vkDestroyImage(g.dev, im.c.image, nullptr);
    if (im.mem) vkFreeMemory(g.dev, im.mem, nullptr);
    im = {};
}

struct Buffer {
    VkBuffer buf{};
    VkDeviceMemory mem{};
    uint8_t* map = nullptr;  // host-visible buffers
};
VkBuffer new_buffer(VkDeviceSize size, const void* next = nullptr)
{
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO, next};
    ci.size = size;
    ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    VkBuffer b;
    check(vkCreateBuffer(g.dev, &ci, nullptr, &b), "vkCreateBuffer");
    return b;
}

// The shared file's frame area as a GPU buffer (no CPU copy), or else host-visible staging plus memcpy.
bool import_host(void* ptr, VkDeviceSize size, Buffer& out)
{
    if (!g.host_memory || !p_host_ptr_props) return false;
    if ((reinterpret_cast<uintptr_t>(ptr) % g.host_align) || (size % g.host_align)) return false;
    VkMemoryHostPointerPropertiesEXT hp{VK_STRUCTURE_TYPE_MEMORY_HOST_POINTER_PROPERTIES_EXT};
    if (p_host_ptr_props(g.dev, VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT, ptr, &hp) != VK_SUCCESS) return false;
    VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    out.buf = new_buffer(size, &ext);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g.dev, out.buf, &mr);
    VkImportMemoryHostPointerInfoEXT imp{VK_STRUCTURE_TYPE_IMPORT_MEMORY_HOST_POINTER_INFO_EXT};
    imp.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_HOST_ALLOCATION_BIT_EXT;
    imp.pHostPointer = ptr;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &imp};
    ai.allocationSize = size;
    ai.memoryTypeIndex = mem_type(hp.memoryTypeBits & mr.memoryTypeBits, 0);
    if (ai.memoryTypeIndex == UINT32_MAX || vkAllocateMemory(g.dev, &ai, nullptr, &out.mem) != VK_SUCCESS) return false;
    vkBindBufferMemory(g.dev, out.buf, out.mem, 0);
    return true;
}
Buffer make_staging(VkDeviceSize size)
{
    Buffer b;
    b.buf = new_buffer(size);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g.dev, b.buf, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT |
                                                         VK_MEMORY_PROPERTY_HOST_CACHED_BIT);
    if (ai.memoryTypeIndex == UINT32_MAX)
        ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    check(vkAllocateMemory(g.dev, &ai, nullptr, &b.mem), "vkAllocateMemory (staging)");
    vkBindBufferMemory(g.dev, b.buf, b.mem, 0);
    check(vkMapMemory(g.dev, b.mem, 0, size, 0, reinterpret_cast<void**>(&b.map)), "vkMapMemory");
    return b;
}

void barrier(VkCommandBuffer cb, VkImage im, VkImageLayout from)
{
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = VK_IMAGE_LAYOUT_GENERAL;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
}

// ---- the layer mix (mix.comp) ----------------------------------------------------------------------------------
const uint32_t kMixSpv[] =
#include "mix.spv.inc"
    ;
struct MixConstants {
    float strength, light, colour;
    uint32_t width, height;
};
struct Mix {
    VkPipeline pipeline{};
    VkPipelineLayout layout{};
} mix;

void make_mix()
{
    VkShaderModuleCreateInfo si{VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO};
    si.codeSize = sizeof kMixSpv;
    si.pCode = kMixSpv;
    VkShaderModule sm;
    check(vkCreateShaderModule(g.dev, &si, nullptr, &sm), "vkCreateShaderModule");
    VkDescriptorSetLayoutBinding b[2] = {};
    for (uint32_t i = 0; i < 2; ++i) {
        b[i].binding = i;
        b[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        b[i].descriptorCount = 1;
        b[i].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
    }
    VkDescriptorSetLayoutCreateInfo dl{VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO};
    dl.flags = VK_DESCRIPTOR_SET_LAYOUT_CREATE_PUSH_DESCRIPTOR_BIT_KHR;
    dl.bindingCount = 2;
    dl.pBindings = b;
    VkDescriptorSetLayout dsl;
    check(vkCreateDescriptorSetLayout(g.dev, &dl, nullptr, &dsl), "vkCreateDescriptorSetLayout");
    VkPushConstantRange pc{VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof(MixConstants)};
    VkPipelineLayoutCreateInfo pl{VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO};
    pl.setLayoutCount = 1;
    pl.pSetLayouts = &dsl;
    pl.pushConstantRangeCount = 1;
    pl.pPushConstantRanges = &pc;
    check(vkCreatePipelineLayout(g.dev, &pl, nullptr, &mix.layout), "vkCreatePipelineLayout");
    VkComputePipelineCreateInfo ci{VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO};
    ci.stage = {VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO};
    ci.stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
    ci.stage.module = sm;
    ci.stage.pName = "main";
    ci.layout = mix.layout;
    check(vkCreateComputePipelines(g.dev, VK_NULL_HANDLE, 1, &ci, nullptr, &mix.pipeline), "vkCreateComputePipelines");
}

// layer_input = layer_input + strength * (light * brightness change + colour * colour change), change = model - input
void record_mix(VkCommandBuffer cb, const CallerImage& layer_input, const CallerImage& model_output, const NitidDlss5Layer& l)
{
    VkDescriptorImageInfo img[2] = {{VK_NULL_HANDLE, layer_input.view, VK_IMAGE_LAYOUT_GENERAL},
                                    {VK_NULL_HANDLE, model_output.view, VK_IMAGE_LAYOUT_GENERAL}};
    VkWriteDescriptorSet w[2] = {};
    for (uint32_t i = 0; i < 2; ++i) {
        w[i].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
        w[i].dstBinding = i;
        w[i].descriptorCount = 1;
        w[i].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_IMAGE;
        w[i].pImageInfo = &img[i];
    }
    vkCmdBindPipeline(cb, VK_PIPELINE_BIND_POINT_COMPUTE, mix.pipeline);
    p_push_descriptors(cb, VK_PIPELINE_BIND_POINT_COMPUTE, mix.layout, 0, 2, w);
    const MixConstants c{l.strength, l.light, l.colour, layer_input.width, layer_input.height};
    vkCmdPushConstants(cb, mix.layout, VK_SHADER_STAGE_COMPUTE_BIT, 0, sizeof c, &c);
    vkCmdDispatch(cb, (c.width + 15) / 16, (c.height + 15) / 16, 1);
}

bool mix_is_identity(const NitidDlss5Layer& l) { return l.strength == 1.0f && l.light == 1.0f && l.colour == 1.0f; }

std::wstring widen(const char* s)
{
    int n = MultiByteToWideChar(CP_UTF8, 0, s, -1, nullptr, 0);
    std::wstring w(size_t(n > 0 ? n - 1 : 0), L'\0');
    if (n > 1) MultiByteToWideChar(CP_UTF8, 0, s, -1, w.data(), n);
    return w;
}

bool process_alive(int pid)
{
    char path[64];
    std::snprintf(path, sizeof path, "Z:\\proc\\%d", pid);
    return GetFileAttributesA(path) != INVALID_FILE_ATTRIBUTES;
}

int linux_pid()
{
    // /proc/self of the process reading it: this one.
    HANDLE f = CreateFileA("Z:\\proc\\self\\stat", GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING, 0, nullptr);
    if (f == INVALID_HANDLE_VALUE) return -1;
    char buf[64] = {};
    DWORD got = 0;
    ReadFile(f, buf, sizeof buf - 1, &got, nullptr);
    CloseHandle(f);
    return std::atoi(buf);
}

// Ends the helper if Nitid is gone or quitting takes too long, whatever the main thread is doing (e.g. stuck in a
// driver call): the helper must never outlive Nitid.
DWORD WINAPI watchdog(void*)
{
    int quitting_ms = 0;
    for (;;) {
        Sleep(500);
        if (g_sh->nitid_pid > 0 && !process_alive(g_sh->nitid_pid)) {
            std::fprintf(stderr, "nitid-dlss5-helper: Nitid is gone, exiting\n");
            TerminateProcess(GetCurrentProcess(), 3);
        }
        quitting_ms = g_sh->quit ? quitting_ms + 500 : 0;
        if (quitting_ms > 5000) {
            std::fprintf(stderr, "nitid-dlss5-helper: shutting down took over 5 s, exiting\n");
            TerminateProcess(GetCurrentProcess(), 4);
        }
    }
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 4) {
        std::fprintf(stderr, "usage: nitid-dlss5-helper.exe <shared file> <nvngx_dlssnr.dll> <data dir>\n");
        return 2;
    }
    // ---- the shared file -------------------------------------------------------------------------------------------
    HANDLE file = CreateFileW(widen(argv[1]).c_str(), GENERIC_READ | GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE,
                              nullptr, OPEN_EXISTING, 0, nullptr);
    if (file == INVALID_HANDLE_VALUE) {
        std::fprintf(stderr, "nitid-dlss5-helper: cannot open %s (%lu)\n", argv[1], GetLastError());
        return 1;
    }
    LARGE_INTEGER fsize{};
    GetFileSizeEx(file, &fsize);
    HANDLE mapping = CreateFileMappingW(file, nullptr, PAGE_READWRITE, 0, 0, nullptr);
    auto* base = mapping ? static_cast<uint8_t*>(MapViewOfFile(mapping, FILE_MAP_ALL_ACCESS, 0, 0, 0)) : nullptr;
    if (!base || size_t(fsize.QuadPart) < sizeof(NitidDlss5Shared)) {
        std::fprintf(stderr, "nitid-dlss5-helper: cannot map %s (%lu)\n", argv[1], GetLastError());
        return 1;
    }
    g_sh = reinterpret_cast<NitidDlss5Shared*>(base);
    NitidDlss5Shared& sh = *g_sh;
    if (sh.magic != NITID_DLSS5_MAGIC || sh.version != NITID_DLSS5_VERSION) fail("protocol mismatch (version %u)", sh.version);
    sh.helper_pid = linux_pid();
    CreateThread(nullptr, 0, watchdog, nullptr, 0, nullptr);
    const uint32_t max_w = sh.max_width, max_h = sh.max_height;
    const VkDeviceSize frame_bytes = VkDeviceSize(max_w) * max_h * 4;

    // ---- GPU, DLSS NR -------------------------------------------------------------------------------------------------
    make_device();
    make_mix();
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir = exe;
    dir.resize(dir.find_last_of("\\/"));
    HMODULE caller = LoadLibraryA((dir + "\\nvngx.dll").c_str());
    if (!caller) fail("cannot load the caller module nvngx.dll (%lu)", GetLastError());
#define CALLER(f) auto f = reinterpret_cast<PFN_##f>(reinterpret_cast<void*>(GetProcAddress(caller, #f)));
    CALLER(caller_load) CALLER(caller_init) CALLER(caller_create) CALLER(caller_evaluate) CALLER(caller_release)
    CALLER(caller_shutdown) CALLER(caller_error)
    if (!caller_load || !caller_evaluate) fail("the caller module nvngx.dll is incomplete");
    if (!caller_load(widen(argv[2]).c_str())) fail("%s", caller_error());
    CreateDirectoryW(widen(argv[3]).c_str(), nullptr);
    unsigned r = caller_init(widen(argv[3]).c_str(), g.inst, g.pd, g.dev);
    if (r != 1) fail("DLSS NR initialisation failed (NGX 0x%08X)", r);

    // ---- frames: the shared file's frame area, read and written by the GPU directly if possible ------------------
    if (sh.file_size < NITID_DLSS5_FRAME_OFFSET + 2 * frame_bytes) fail("shared file too small");
    uint8_t* frames = base + NITID_DLSS5_FRAME_OFFSET;
    Buffer io, staging;
    const bool staged = !import_host(frames, 2 * frame_bytes, io);
    if (staged) io = staging = make_staging(2 * frame_bytes);
    sh.host_import = !staged;

    VkCommandPoolCreateInfo pci{VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO};
    pci.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
    pci.queueFamilyIndex = g.family;
    VkCommandPool pool;
    check(vkCreateCommandPool(g.dev, &pci, nullptr, &pool), "vkCreateCommandPool");
    VkCommandBufferAllocateInfo cai{VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO};
    cai.commandPool = pool;
    cai.commandBufferCount = 1;
    VkCommandBuffer cb;
    check(vkAllocateCommandBuffers(g.dev, &cai, &cb), "vkAllocateCommandBuffers");
    VkFenceCreateInfo fci{VK_STRUCTURE_TYPE_FENCE_CREATE_INFO};
    VkFence fence;
    check(vkCreateFence(g.dev, &fci, nullptr, &fence), "vkCreateFence");
    VkQueryPoolCreateInfo qpi{VK_STRUCTURE_TYPE_QUERY_POOL_CREATE_INFO};
    qpi.queryType = VK_QUERY_TYPE_TIMESTAMP;
    qpi.queryCount = 2 + 2 * NITID_DLSS5_MAX_LAYERS;  // the whole run, then each layer
    VkQueryPool qp;
    check(vkCreateQueryPool(g.dev, &qpi, nullptr, &qp), "vkCreateQueryPool");
    auto begin = [&] {
        vkResetCommandBuffer(cb, 0);
        VkCommandBufferBeginInfo bi{VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO};
        bi.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
        vkBeginCommandBuffer(cb, &bi);
    };
    auto submit = [&] {
        vkEndCommandBuffer(cb);
        VkSubmitInfo si{VK_STRUCTURE_TYPE_SUBMIT_INFO};
        si.commandBufferCount = 1;
        si.pCommandBuffers = &cb;
        check(vkQueueSubmit(g.queue, 1, &si, fence), "vkQueueSubmit");
        check(vkWaitForFences(g.dev, 1, &fence, VK_TRUE, 5'000'000'000ull), "vkWaitForFences");
        vkResetFences(g.dev, 1, &fence);
    };

    status("ready: %s%s", sh.gpu_name, staged ? " (frames copied through staging memory)" : "");
    MemoryBarrier();
    sh.state = NITID_DLSS5_READY;

    // ---- requests ---------------------------------------------------------------------------------------------------------
    // color: the frame going through the layers (each mix writes its result back into it); output: one model's output.
    Image color, output, motion;
    uint32_t cur_w = 0, cur_h = 0;
    constexpr uint32_t kLayers = NITID_DLSS5_MAX_LAYERS;
    CallerTuning cur[kLayers] = {};
    bool live[kLayers] = {};        // the layer's effect exists, created with cur[i]
    bool fresh[kLayers] = {};       // its next run starts without history (new, or skipped last time)
    uint32_t last = sh.seq_req;
    auto idle_since = std::chrono::steady_clock::now(), checked = idle_since;
    while (!sh.quit) {
        if (sh.seq_req == last) {
            // Yield while requests are coming; after a second without one, sleep (1 ms granularity).
            const auto now = std::chrono::steady_clock::now();
            if (now - idle_since < std::chrono::seconds(1)) SwitchToThread();
            else Sleep(1);
            if (now - checked > std::chrono::milliseconds(500)) {
                checked = now;
                if (sh.nitid_pid > 0 && !process_alive(sh.nitid_pid)) break;  // Nitid is gone
            }
            continue;
        }
        MemoryBarrier();
        const uint32_t seq = sh.seq_req;
        const auto t0 = std::chrono::steady_clock::now();
        const uint32_t w = sh.width, h = sh.height;
        const VkDeviceSize bytes = VkDeviceSize(w) * h * 4;
        const uint32_t n = std::clamp(sh.layer_count, 1u, kLayers);
        NitidDlss5Layer layers[kLayers];
        std::memcpy(layers, sh.layers, sizeof layers);
        sh.created = 0;
        for (float& v : sh.layer_gpu_ms) v = 0;
        r = 1;
        if (w < 64 || h < 64 || w > max_w || h > max_h) {
            r = 0;
            status("bad frame size %ux%u", w, h);
        }
        // New size: new images, every layer's effect again.
        if (r == 1 && (w != cur_w || h != cur_h)) {
            vkDeviceWaitIdle(g.dev);
            caller_release(kLayers);
            for (bool& l : live) l = false;
            free_image(color), free_image(output), free_image(motion);
            color = make_image(w, h, VK_FORMAT_R8G8B8A8_UNORM);
            output = make_image(w, h, VK_FORMAT_R8G8B8A8_UNORM);
            motion = make_image(w, h, VK_FORMAT_R16G16_SFLOAT);
            begin();
            for (Image* im : {&color, &output, &motion}) barrier(cb, im->c.image, VK_IMAGE_LAYOUT_UNDEFINED);
            VkClearColorValue zero{};
            VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
            vkCmdClearColorImage(cb, motion.c.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
            submit();
            cur_w = w, cur_h = h;
        }
        // Layers past the count: released (their GPU memory back). Others: (re)created when their model settings change.
        for (uint32_t i = 0; r == 1 && i < kLayers; ++i) {
            if (i >= n) {
                if (live[i]) vkDeviceWaitIdle(g.dev), caller_release(i), live[i] = false;
                continue;
            }
            if (!layers[i].enabled) continue;
            const NitidDlss5Layer& l = layers[i];
            const CallerTuning t{l.style, l.intensity, l.local_tone, l.local_structure, l.skin_structure};
            if (live[i] && !std::memcmp(&t, &cur[i], sizeof t)) continue;
            vkDeviceWaitIdle(g.dev);
            caller_release(i);
            begin();
            r = caller_create(cb, i, w, h, &t);
            submit();
            live[i] = r == 1;
            if (r != 1) {
                status("DLSS NR: creating layer %u's effect failed (NGX 0x%08X)", i + 1, r);
                break;
            }
            cur[i] = t;
            fresh[i] = true;
            sh.created |= 1u << i;
        }
        if (r == 1) {
            if (staged) std::memcpy(staging.map, frames, bytes);
            begin();
            vkCmdResetQueryPool(cb, qp, 0, 2 + 2 * kLayers);
            VkBufferImageCopy c{};
            c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
            c.imageExtent = {w, h, 1};
            vkCmdCopyBufferToImage(cb, io.buf, color.c.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
            barrier(cb, color.c.image, VK_IMAGE_LAYOUT_GENERAL);
            vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 0);
            bool ran[kLayers] = {};
            for (uint32_t i = 0; i < n && r == 1; ++i) {
                if (!layers[i].enabled) {
                    fresh[i] = true;  // history from before the gap would be wrong
                    // (its timestamps are still written: reading results waits for every query in the range)
                    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 2 + 2 * i);
                    vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 3 + 2 * i);
                    continue;
                }
                vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 2 + 2 * i);
                CallerEval e{color.c, output.c, motion.c, sh.reset || fresh[i]};
                r = caller_evaluate(cb, i, &e);
                barrier(cb, output.c.image, VK_IMAGE_LAYOUT_GENERAL);
                if (mix_is_identity(layers[i])) {
                    std::swap(color, output);  // the model's output is the next input as it is
                } else {
                    record_mix(cb, color.c, output.c, layers[i]);
                    barrier(cb, color.c.image, VK_IMAGE_LAYOUT_GENERAL);
                }
                vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 3 + 2 * i);
                ran[i] = true;
                fresh[i] = false;
                if (r != 1) status("DLSS NR: layer %u failed (NGX 0x%08X)", i + 1, r);
            }
            vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 1);
            c.bufferOffset = frame_bytes;  // the output frame follows the input
            vkCmdCopyImageToBuffer(cb, color.c.image, VK_IMAGE_LAYOUT_GENERAL, io.buf, 1, &c);
            submit();
            if (staged) std::memcpy(frames + frame_bytes, staging.map + frame_bytes, bytes);
            // Timestamps: only pairs that were written, and never waiting (the fence is done, so they are too; a
            // query that was never written would make WAIT_BIT spin forever).
            auto pair_ms = [&](uint32_t first) {
                uint64_t ts[2] = {};
                if (vkGetQueryPoolResults(g.dev, qp, first, 2, sizeof ts, ts, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT) != VK_SUCCESS)
                    return 0.0f;
                return float(double(ts[1] - ts[0]) * g.ts_period / 1e6);
            };
            sh.gpu_ms = pair_ms(0);
            for (uint32_t i = 0; i < n; ++i)
                if (ran[i]) sh.layer_gpu_ms[i] = pair_ms(2 + 2 * i);
        }
        sh.result = r;
        sh.helper_ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        MemoryBarrier();
        sh.seq_resp = seq;
        last = seq;
        idle_since = std::chrono::steady_clock::now();
    }
    vkDeviceWaitIdle(g.dev);
    caller_release(NITID_DLSS5_MAX_LAYERS);
    caller_shutdown(g.dev);
    sh.state = NITID_DLSS5_EXITED;
    return 0;
}
