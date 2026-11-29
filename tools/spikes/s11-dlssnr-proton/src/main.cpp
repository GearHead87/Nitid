// S11: runs DLSS Neural Rendering (nvngx_dlssnr.dll, NGX feature 18) on a short clip, under Proton.
//
//   s11-dlssnr.exe <nvngx_dlssnr.dll> <frames.rgba> <width> <height> <count> <out.rgba> <report.txt>
//                  [style intensity sharpness]
//
// frames.rgba: <count> frames of width x height RGBA8. Each frame goes through DLSS NR in turn (history kept,
// reset on the first one, no motion vectors); every output frame is written to out.rgba. The report lists each
// step's NGX result, the parameters the DLL read, and the time per frame (CPU and GPU).
#include "shim.h"

#include <windows.h>

#include <algorithm>
#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <string>
#include <vector>

namespace {

FILE* g_report;
void say(const char* fmt, auto... a)
{
    std::printf(fmt, a...);
    std::printf("\n");
    if (g_report) std::fprintf(g_report, fmt, a...), std::fprintf(g_report, "\n"), std::fflush(g_report);
}
[[noreturn]] void die(const char* fmt, auto... a)
{
    say(fmt, a...);
    say("RESULT: FAIL");
    std::exit(1);
}

// ---- Vulkan, loaded from vulkan-1.dll (winevulkan under Proton) -------------------------------------------------
PFN_vkGetInstanceProcAddr gipa;
#define VKFN(name) PFN_##name name
VKFN(vkCreateInstance); VKFN(vkEnumeratePhysicalDevices); VKFN(vkGetPhysicalDeviceProperties);
VKFN(vkGetPhysicalDeviceQueueFamilyProperties); VKFN(vkEnumerateDeviceExtensionProperties);
VKFN(vkGetPhysicalDeviceFeatures2); VKFN(vkCreateDevice); VKFN(vkGetDeviceProcAddr);
VKFN(vkGetPhysicalDeviceMemoryProperties); VKFN(vkGetDeviceQueue); VKFN(vkCreateCommandPool);
VKFN(vkAllocateCommandBuffers); VKFN(vkBeginCommandBuffer); VKFN(vkEndCommandBuffer); VKFN(vkQueueSubmit);
VKFN(vkCreateFence); VKFN(vkWaitForFences); VKFN(vkResetFences); VKFN(vkResetCommandBuffer); VKFN(vkCreateImage);
VKFN(vkGetImageMemoryRequirements); VKFN(vkAllocateMemory); VKFN(vkBindImageMemory); VKFN(vkCreateImageView);
VKFN(vkCreateBuffer); VKFN(vkGetBufferMemoryRequirements); VKFN(vkBindBufferMemory); VKFN(vkMapMemory);
VKFN(vkCmdPipelineBarrier); VKFN(vkCmdCopyBufferToImage); VKFN(vkCmdCopyImageToBuffer); VKFN(vkCmdClearColorImage);
VKFN(vkCreateQueryPool); VKFN(vkCmdResetQueryPool); VKFN(vkCmdWriteTimestamp); VKFN(vkGetQueryPoolResults);
VKFN(vkDeviceWaitIdle);

void check(VkResult r, const char* what)
{
    if (r != VK_SUCCESS) die("%s failed: VkResult %d", what, int(r));
}

struct Gpu {
    VkInstance inst;
    VkPhysicalDevice pd;
    VkDevice dev;
    uint32_t family;
    VkQueue queue;
    VkPhysicalDeviceMemoryProperties mem;
    float ts_period;
};

uint32_t mem_type(const Gpu& g, uint32_t bits, VkMemoryPropertyFlags want)
{
    for (uint32_t i = 0; i < g.mem.memoryTypeCount; ++i)
        if ((bits & (1u << i)) && (g.mem.memoryTypes[i].propertyFlags & want) == want) return i;
    die("no memory type");
}

Gpu make_gpu()
{
    HMODULE vk = LoadLibraryA("vulkan-1.dll");
    if (!vk) die("vulkan-1.dll not found");
    gipa = reinterpret_cast<PFN_vkGetInstanceProcAddr>(GetProcAddress(vk, "vkGetInstanceProcAddr"));
    vkCreateInstance = reinterpret_cast<PFN_vkCreateInstance>(gipa(nullptr, "vkCreateInstance"));
    Gpu g{};
    VkApplicationInfo app{VK_STRUCTURE_TYPE_APPLICATION_INFO};
    app.pApplicationName = "nitid-s11";
    app.apiVersion = VK_API_VERSION_1_3;
    VkInstanceCreateInfo ici{VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO};
    ici.pApplicationInfo = &app;
    check(vkCreateInstance(&ici, nullptr, &g.inst), "vkCreateInstance");
#define LOADI(name) name = reinterpret_cast<PFN_##name>(gipa(g.inst, #name))
    LOADI(vkEnumeratePhysicalDevices); LOADI(vkGetPhysicalDeviceProperties);
    LOADI(vkGetPhysicalDeviceQueueFamilyProperties); LOADI(vkEnumerateDeviceExtensionProperties);
    LOADI(vkGetPhysicalDeviceFeatures2); LOADI(vkCreateDevice); LOADI(vkGetDeviceProcAddr);
    LOADI(vkGetPhysicalDeviceMemoryProperties);

    uint32_t n = 0;
    vkEnumeratePhysicalDevices(g.inst, &n, nullptr);
    std::vector<VkPhysicalDevice> pds(n);
    vkEnumeratePhysicalDevices(g.inst, &n, pds.data());
    VkPhysicalDeviceProperties props{};
    for (auto pd : pds) {
        vkGetPhysicalDeviceProperties(pd, &props);
        if (props.vendorID == 0x10DE) { g.pd = pd; break; }
    }
    if (!g.pd) die("no NVIDIA GPU");
    g.ts_period = props.limits.timestampPeriod;
    say("GPU: %s, driver %u.%u (Vulkan %u.%u)", props.deviceName, props.driverVersion >> 22,
        (props.driverVersion >> 14) & 0xff, VK_API_VERSION_MAJOR(props.apiVersion), VK_API_VERSION_MINOR(props.apiVersion));
    vkGetPhysicalDeviceMemoryProperties(g.pd, &g.mem);

    vkGetPhysicalDeviceQueueFamilyProperties(g.pd, &n, nullptr);
    std::vector<VkQueueFamilyProperties> fams(n);
    vkGetPhysicalDeviceQueueFamilyProperties(g.pd, &n, fams.data());
    g.family = UINT32_MAX;
    for (uint32_t i = 0; i < n; ++i)
        if (fams[i].queueFlags & VK_QUEUE_GRAPHICS_BIT) { g.family = i; break; }

    // The extensions NGX's Vulkan path needs (they are in the DLL's strings, as for DLSS SR / DLSS-G).
    const char* want[] = {"VK_NVX_binary_import", "VK_NVX_image_view_handle", "VK_KHR_push_descriptor",
                          "VK_KHR_buffer_device_address"};
    vkEnumerateDeviceExtensionProperties(g.pd, nullptr, &n, nullptr);
    std::vector<VkExtensionProperties> exts(n);
    vkEnumerateDeviceExtensionProperties(g.pd, nullptr, &n, exts.data());
    std::vector<const char*> on;
    for (auto* w : want) {
        bool have = std::any_of(exts.begin(), exts.end(), [&](auto& e) { return !std::strcmp(e.extensionName, w); });
        say("device extension %s: %s", w, have ? "yes" : "NO");
        if (have) on.push_back(w);
    }

    // Enable every core feature the GPU has (NGX expects e.g. bufferDeviceAddress, shaderInt64...).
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
#define LOADD(name) name = reinterpret_cast<PFN_##name>(vkGetDeviceProcAddr(g.dev, #name))
    LOADD(vkGetDeviceQueue); LOADD(vkCreateCommandPool); LOADD(vkAllocateCommandBuffers); LOADD(vkBeginCommandBuffer);
    LOADD(vkEndCommandBuffer); LOADD(vkQueueSubmit); LOADD(vkCreateFence); LOADD(vkWaitForFences); LOADD(vkResetFences);
    LOADD(vkResetCommandBuffer); LOADD(vkCreateImage); LOADD(vkGetImageMemoryRequirements); LOADD(vkAllocateMemory);
    LOADD(vkBindImageMemory); LOADD(vkCreateImageView); LOADD(vkCreateBuffer); LOADD(vkGetBufferMemoryRequirements);
    LOADD(vkBindBufferMemory); LOADD(vkMapMemory); LOADD(vkCmdPipelineBarrier); LOADD(vkCmdCopyBufferToImage);
    LOADD(vkCmdCopyImageToBuffer); LOADD(vkCmdClearColorImage); LOADD(vkCreateQueryPool); LOADD(vkCmdResetQueryPool);
    LOADD(vkCmdWriteTimestamp); LOADD(vkGetQueryPoolResults); LOADD(vkDeviceWaitIdle);
    vkGetDeviceQueue(g.dev, g.family, 0, &g.queue);
    return g;
}

struct Img {
    ShimImage s{};
};
Img make_image(const Gpu& g, uint32_t w, uint32_t h, VkFormat fmt)
{
    VkImageCreateInfo ci{VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO};
    ci.imageType = VK_IMAGE_TYPE_2D;
    ci.format = fmt;
    ci.extent = {w, h, 1};
    ci.mipLevels = ci.arrayLayers = 1;
    ci.samples = VK_SAMPLE_COUNT_1_BIT;
    ci.usage = VK_IMAGE_USAGE_SAMPLED_BIT | VK_IMAGE_USAGE_STORAGE_BIT | VK_IMAGE_USAGE_TRANSFER_SRC_BIT |
               VK_IMAGE_USAGE_TRANSFER_DST_BIT;
    Img im;
    check(vkCreateImage(g.dev, &ci, nullptr, &im.s.image), "vkCreateImage");
    VkMemoryRequirements mr;
    vkGetImageMemoryRequirements(g.dev, im.s.image, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(g, mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    VkDeviceMemory m;
    check(vkAllocateMemory(g.dev, &ai, nullptr, &m), "vkAllocateMemory");
    vkBindImageMemory(g.dev, im.s.image, m, 0);
    VkImageViewCreateInfo vi{VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO};
    vi.image = im.s.image;
    vi.viewType = VK_IMAGE_VIEW_TYPE_2D;
    vi.format = fmt;
    vi.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    check(vkCreateImageView(g.dev, &vi, nullptr, &im.s.view), "vkCreateImageView");
    im.s.format = fmt;
    im.s.width = w;
    im.s.height = h;
    return im;
}

struct Buf {
    VkBuffer buf;
    uint8_t* map;
};
Buf make_buffer(const Gpu& g, VkDeviceSize size)
{
    VkBufferCreateInfo ci{VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO};
    ci.size = size;
    ci.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT | VK_BUFFER_USAGE_TRANSFER_DST_BIT;
    Buf b{};
    check(vkCreateBuffer(g.dev, &ci, nullptr, &b.buf), "vkCreateBuffer");
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g.dev, b.buf, &mr);
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(g, mr.memoryTypeBits,
                                  VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
    VkDeviceMemory m;
    check(vkAllocateMemory(g.dev, &ai, nullptr, &m), "vkAllocateMemory");
    vkBindBufferMemory(g.dev, b.buf, m, 0);
    check(vkMapMemory(g.dev, m, 0, size, 0, reinterpret_cast<void**>(&b.map)), "vkMapMemory");
    return b;
}

void barrier(VkCommandBuffer cb, VkImage im, VkImageLayout from, VkImageLayout to)
{
    VkImageMemoryBarrier b{VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER};
    b.srcAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.dstAccessMask = VK_ACCESS_MEMORY_READ_BIT | VK_ACCESS_MEMORY_WRITE_BIT;
    b.oldLayout = from;
    b.newLayout = to;
    b.srcQueueFamilyIndex = b.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
    b.image = im;
    b.subresourceRange = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdPipelineBarrier(cb, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, VK_PIPELINE_STAGE_ALL_COMMANDS_BIT, 0, 0, nullptr, 0,
                         nullptr, 1, &b);
}

std::wstring widen(const char* s)
{
    std::wstring w(std::strlen(s), L'\0');
    for (size_t i = 0; i < w.size(); ++i) w[i] = wchar_t(static_cast<unsigned char>(s[i]));
    return w;
}

const char* ngx(unsigned r)
{
    static char buf[32];
    std::snprintf(buf, sizeof buf, "0x%08X%s", r, r == 1 ? " (success)" : "");
    return buf;
}

} // namespace

int main(int argc, char** argv)
{
    if (argc < 8) {
        std::printf("usage: %s dll frames.rgba w h count out.rgba report.txt [style intensity sharpness]\n", argv[0]);
        return 2;
    }
    g_report = std::fopen(argv[7], "w");
    const uint32_t w = std::atoi(argv[3]), h = std::atoi(argv[4]);
    const int count = std::atoi(argv[5]);
    ShimTuning tuning{0, 0, 1, 1.0f, 1.0f, 1.0f, -1.0f};
    float sharpness = 0.0f;
    if (argc > 8) tuning.style = std::atoi(argv[8]);
    if (argc > 9) tuning.intensity = float(std::atof(argv[9]));
    if (argc > 10) sharpness = float(std::atof(argv[10]));
    say("frames: %d x %ux%u, style %u, intensity %.2f, sharpness %.2f", count, w, h, tuning.style, tuning.intensity,
        sharpness);

    FILE* in = std::fopen(argv[2], "rb");
    if (!in) die("cannot open %s", argv[2]);
    const size_t bytes = size_t(w) * h * 4;
    std::vector<uint8_t> frames(bytes * count);
    if (std::fread(frames.data(), 1, frames.size(), in) != frames.size()) die("short input");
    std::fclose(in);

    Gpu g = make_gpu();

    // Our caller module, named nvngx.dll, next to this program.
    char exe[MAX_PATH];
    GetModuleFileNameA(nullptr, exe, MAX_PATH);
    std::string dir = exe;
    dir.resize(dir.find_last_of("\\/"));
    HMODULE shim = LoadLibraryA((dir + "\\nvngx.dll").c_str());
    if (!shim) die("cannot load our nvngx.dll (%lu)", GetLastError());
#define SHIM(name) auto name = reinterpret_cast<PFN_##name>(GetProcAddress(shim, #name))
    SHIM(shim_load); SHIM(shim_init); SHIM(shim_create); SHIM(shim_evaluate); SHIM(shim_release);
    SHIM(shim_shutdown); SHIM(shim_error); SHIM(shim_param_log); SHIM(shim_trace);

    auto t0 = std::chrono::steady_clock::now();
    auto ms_since = [&](auto t) { return std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t).count(); };
    std::wstring dll = widen(argv[1]);
    unsigned r = shim_load(dll.c_str());
    say("load nvngx_dlssnr.dll: %s %s (%.0f ms)", r ? "ok" : "FAILED", r ? "" : shim_error(), ms_since(t0));
    if (!r) die("stop");

    std::wstring data = dir.empty() ? L"." : widen(dir.c_str());
    unsigned init = 0;
    for (unsigned ver : {0x15u, 0x14u, 0x13u}) {
        t0 = std::chrono::steady_clock::now();
        init = shim_init(data.c_str(), g.inst, g.pd, g.dev, ver);
        say("NVSDK_NGX_VULKAN_Init_Ext (API 0x%X): %s (%.0f ms)", ver, ngx(init), ms_since(t0));
        if (*shim_trace()) say("trace so far:\n%s", shim_trace());
        if (init == 1) break;
    }
    if (init != 1) die("init failed");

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
    qpi.queryCount = 2;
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
        check(vkWaitForFences(g.dev, 1, &fence, VK_TRUE, 10'000'000'000ull), "vkWaitForFences");
        vkResetFences(g.dev, 1, &fence);
    };

    Img color = make_image(g, w, h, VK_FORMAT_R8G8B8A8_UNORM);
    Img output = make_image(g, w, h, VK_FORMAT_R8G8B8A8_UNORM);
    Img motion = make_image(g, w, h, VK_FORMAT_R16G16_SFLOAT);
    Buf up = make_buffer(g, bytes), down = make_buffer(g, bytes);

    begin();
    for (auto* im : {&color, &output, &motion}) barrier(cb, im->s.image, VK_IMAGE_LAYOUT_UNDEFINED, VK_IMAGE_LAYOUT_GENERAL);
    VkClearColorValue zero{};
    VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
    vkCmdClearColorImage(cb, motion.s.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
    t0 = std::chrono::steady_clock::now();
    r = shim_create(cb, w, h, &tuning);
    submit();
    say("NVSDK_NGX_VULKAN_CreateFeature(18): %s (%.0f ms)", ngx(r), ms_since(t0));
    if (r != 1) {
        say("parameters the DLL read:\n%s", shim_param_log());
        say("trace:\n%s", shim_trace());
        die("create failed");
    }

    FILE* out = std::fopen(argv[6], "wb");
    std::vector<double> cpu, gpu;
    for (int i = 0; i < count; ++i) {
        std::memcpy(up.map, frames.data() + bytes * i, bytes);
        auto f0 = std::chrono::steady_clock::now();
        begin();
        vkCmdResetQueryPool(cb, qp, 0, 2);
        VkBufferImageCopy c{};
        c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
        c.imageExtent = {w, h, 1};
        vkCmdCopyBufferToImage(cb, up.buf, color.s.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
        barrier(cb, color.s.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 0);
        ShimEval e{color.s, output.s, motion.s, i == 0 ? 1u : 0u, sharpness};
        r = shim_evaluate(cb, &e);
        vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 1);
        barrier(cb, output.s.image, VK_IMAGE_LAYOUT_GENERAL, VK_IMAGE_LAYOUT_GENERAL);
        vkCmdCopyImageToBuffer(cb, output.s.image, VK_IMAGE_LAYOUT_GENERAL, down.buf, 1, &c);
        submit();
        double c_ms = ms_since(f0);
        uint64_t ts[2] = {};
        vkGetQueryPoolResults(g.dev, qp, 0, 2, sizeof ts, ts, sizeof(uint64_t), VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
        double g_ms = double(ts[1] - ts[0]) * g.ts_period / 1e6;
        if (r != 1) die("NVSDK_NGX_VULKAN_EvaluateFeature, frame %d: %s", i, ngx(r));
        cpu.push_back(c_ms);
        gpu.push_back(g_ms);
        std::fwrite(down.map, 1, bytes, out);
        say("frame %d: evaluate %s, GPU %.2f ms, round trip %.2f ms", i, ngx(r), g_ms, c_ms);
    }
    std::fclose(out);
    auto median = [](std::vector<double> v) {
        std::sort(v.begin(), v.end());
        return v[v.size() / 2];
    };
    // The first frames include warm-up; the median is over all of them.
    say("median GPU %.2f ms, median round trip %.2f ms (%d frames)", median(gpu), median(cpu), count);
    say("parameters the DLL read:\n%s", shim_param_log());
    if (*shim_trace()) say("trace:\n%s", shim_trace());

    vkDeviceWaitIdle(g.dev);
    say("release: %s", ngx(shim_release()));
    say("shutdown: %s", ngx(shim_shutdown(g.dev)));
    say("RESULT: PASS");
    return 0;
}
