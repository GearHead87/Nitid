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
std::string g_note;  // why the gpu transport was not used (shown in the "ready" line)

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
    X(vkCmdResetQueryPool) X(vkCmdWriteTimestamp) X(vkGetQueryPoolResults) X(vkDeviceWaitIdle)
#define DECL(f) PFN_##f f;
VK_FUNCS(DECL)
DEV_FUNCS(DECL)
PFN_vkGetMemoryWin32HandleKHR p_get_win32_handle;
PFN_vkGetMemoryHostPointerPropertiesEXT p_host_ptr_props;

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
    bool win32_memory = false, host_memory = false;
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
    if ((g.win32_memory = has_ext(exts, VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME)))
        on.push_back(VK_KHR_EXTERNAL_MEMORY_WIN32_EXTENSION_NAME);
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
    p_get_win32_handle = reinterpret_cast<PFN_vkGetMemoryWin32HandleKHR>(vkGetDeviceProcAddr(g.dev, "vkGetMemoryWin32HandleKHR"));
    p_host_ptr_props = reinterpret_cast<PFN_vkGetMemoryHostPointerPropertiesEXT>(
        vkGetDeviceProcAddr(g.dev, "vkGetMemoryHostPointerPropertiesEXT"));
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

// gpu transport: a device-local buffer whose memory Nitid can map too. Returns false if it can't be exported.
using HandleToFd = long(__cdecl*)(HANDLE, unsigned, int*, unsigned*);
bool make_exported(VkDeviceSize size, Buffer& out, int& fd)
{
    if (!g.win32_memory || !p_get_win32_handle) return g_note = "no VK_KHR_external_memory_win32", false;
    auto handle_to_fd = reinterpret_cast<HandleToFd>(
        reinterpret_cast<void*>(GetProcAddress(GetModuleHandleA("ntdll.dll"), "wine_server_handle_to_fd")));
    if (!handle_to_fd) return g_note = "not running under Wine/Proton", false;
    VkExternalMemoryBufferCreateInfo ext{VK_STRUCTURE_TYPE_EXTERNAL_MEMORY_BUFFER_CREATE_INFO};
    ext.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    out.buf = new_buffer(size, &ext);
    VkMemoryRequirements mr;
    vkGetBufferMemoryRequirements(g.dev, out.buf, &mr);
    VkMemoryDedicatedAllocateInfo ded{VK_STRUCTURE_TYPE_MEMORY_DEDICATED_ALLOCATE_INFO};
    ded.buffer = out.buf;
    VkExportMemoryAllocateInfo exp{VK_STRUCTURE_TYPE_EXPORT_MEMORY_ALLOCATE_INFO, &ded};
    exp.handleTypes = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    VkMemoryAllocateInfo ai{VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO, &exp};
    ai.allocationSize = mr.size;
    ai.memoryTypeIndex = mem_type(mr.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
    if (vkAllocateMemory(g.dev, &ai, nullptr, &out.mem) != VK_SUCCESS) return g_note = "exportable memory: allocation failed", false;
    vkBindBufferMemory(g.dev, out.buf, out.mem, 0);
    VkMemoryGetWin32HandleInfoKHR hi{VK_STRUCTURE_TYPE_MEMORY_GET_WIN32_HANDLE_INFO_KHR};
    hi.memory = out.mem;
    hi.handleType = VK_EXTERNAL_MEMORY_HANDLE_TYPE_OPAQUE_WIN32_BIT;
    HANDLE h = nullptr;
    VkResult r = p_get_win32_handle(g.dev, &hi, &h);
    if (r != VK_SUCCESS || !h) return g_note = "vkGetMemoryWin32HandleKHR failed (" + std::to_string(int(r)) + ")", false;
    unsigned options = 0;
    long st = handle_to_fd(h, 0, &fd, &options);
    if (st != 0 || fd < 0) {
        char buf[96];
        std::snprintf(buf, sizeof buf, "wine_server_handle_to_fd failed (status 0x%lx)", st);
        return g_note = buf, false;
    }
    return true;
}

// host transport: the shared file's frame area as a GPU buffer (no CPU copy), or host-visible staging plus memcpy.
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
    const uint32_t max_w = sh.max_width, max_h = sh.max_height;
    const VkDeviceSize frame_bytes = VkDeviceSize(max_w) * max_h * 4;

    // ---- GPU, DLSS NR -------------------------------------------------------------------------------------------------
    make_device();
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

    // ---- frame transport ------------------------------------------------------------------------------------------------
    Buffer in_buf, out_buf, staging;
    bool staged = false;
    sh.transport = 0;
    if (sh.want_transport == NITID_DLSS5_GPU) {
        int in_fd = -1, out_fd = -1;
        if (make_exported(frame_bytes, in_buf, in_fd) && make_exported(frame_bytes, out_buf, out_fd)) {
            sh.in_fd = in_fd;
            sh.out_fd = out_fd;
            sh.buffer_size = frame_bytes;
            sh.buffers_gen = 1;
            sh.transport = NITID_DLSS5_GPU;
        } else {
            in_buf = out_buf = {};  // (leaks the half-made buffer: one-off, at start)
        }
    }
    if (!sh.transport) {
        if (sh.file_size < NITID_DLSS5_FRAME_OFFSET + 2 * frame_bytes) fail("shared file too small for host transport");
        uint8_t* frames = base + NITID_DLSS5_FRAME_OFFSET;
        if (import_host(frames, 2 * frame_bytes, in_buf)) {
            out_buf = in_buf;  // one buffer over both frames; the output is at +frame_bytes
        } else {
            staging = make_staging(2 * frame_bytes);
            in_buf = out_buf = staging;
            staged = true;
        }
        sh.transport = NITID_DLSS5_HOST;
    }
    const VkDeviceSize out_offset = sh.transport == NITID_DLSS5_HOST ? frame_bytes : 0;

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
        check(vkWaitForFences(g.dev, 1, &fence, VK_TRUE, 5'000'000'000ull), "vkWaitForFences");
        vkResetFences(g.dev, 1, &fence);
    };

    const char* how = sh.transport == NITID_DLSS5_GPU ? "shared GPU memory" : staged ? "shared file + copy" : "shared file";
    if (sh.want_transport == NITID_DLSS5_GPU && sh.transport != NITID_DLSS5_GPU)
        status("ready: %s, %s (shared GPU memory not available: %s)", sh.gpu_name, how, g_note.c_str());
    else
        status("ready: %s, %s", sh.gpu_name, how);
    MemoryBarrier();
    sh.state = NITID_DLSS5_READY;

    // ---- requests ---------------------------------------------------------------------------------------------------------
    Image color, output, motion;
    uint32_t cur_w = 0, cur_h = 0;
    CallerTuning cur{~0u, 0, 0, 0, 0};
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
        sh.created = 0;
        if (w < 64 || h < 64 || w > max_w || h > max_h) {
            sh.result = 0;
            status("bad frame size %ux%u", w, h);
        } else {
            CallerTuning t{sh.style, sh.intensity, sh.local_tone, sh.local_structure, sh.skin_structure};
            r = 1;
            if (w != cur_w || h != cur_h || std::memcmp(&t, &cur, sizeof t)) {
                vkDeviceWaitIdle(g.dev);
                caller_release();
                if (w != cur_w || h != cur_h) {
                    free_image(color), free_image(output), free_image(motion);
                    color = make_image(w, h, VK_FORMAT_R8G8B8A8_UNORM);
                    output = make_image(w, h, VK_FORMAT_R8G8B8A8_UNORM);
                    motion = make_image(w, h, VK_FORMAT_R16G16_SFLOAT);
                }
                begin();
                for (Image* im : {&color, &output, &motion}) barrier(cb, im->c.image, VK_IMAGE_LAYOUT_UNDEFINED);
                VkClearColorValue zero{};
                VkImageSubresourceRange range{VK_IMAGE_ASPECT_COLOR_BIT, 0, 1, 0, 1};
                vkCmdClearColorImage(cb, motion.c.image, VK_IMAGE_LAYOUT_GENERAL, &zero, 1, &range);
                r = caller_create(cb, w, h, &t);
                submit();
                if (r == 1) {
                    cur_w = w, cur_h = h, cur = t;
                    sh.created = 1;
                } else {
                    cur_w = cur_h = 0;
                    status("DLSS NR: creating the effect failed (NGX 0x%08X)", r);
                }
            }
            if (r == 1) {
                uint8_t* frames = base + NITID_DLSS5_FRAME_OFFSET;
                if (staged) std::memcpy(staging.map, frames, bytes);
                begin();
                vkCmdResetQueryPool(cb, qp, 0, 2);
                VkBufferImageCopy c{};
                c.imageSubresource = {VK_IMAGE_ASPECT_COLOR_BIT, 0, 0, 1};
                c.imageExtent = {w, h, 1};
                vkCmdCopyBufferToImage(cb, in_buf.buf, color.c.image, VK_IMAGE_LAYOUT_GENERAL, 1, &c);
                barrier(cb, color.c.image, VK_IMAGE_LAYOUT_GENERAL);
                vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, qp, 0);
                CallerEval e{color.c, output.c, motion.c, sh.reset};
                r = caller_evaluate(cb, &e);
                vkCmdWriteTimestamp(cb, VK_PIPELINE_STAGE_BOTTOM_OF_PIPE_BIT, qp, 1);
                barrier(cb, output.c.image, VK_IMAGE_LAYOUT_GENERAL);
                c.bufferOffset = out_offset;
                vkCmdCopyImageToBuffer(cb, output.c.image, VK_IMAGE_LAYOUT_GENERAL, out_buf.buf, 1, &c);
                submit();
                if (staged) std::memcpy(frames + frame_bytes, staging.map + frame_bytes, bytes);
                uint64_t ts[2] = {};
                vkGetQueryPoolResults(g.dev, qp, 0, 2, sizeof ts, ts, sizeof(uint64_t),
                                      VK_QUERY_RESULT_64_BIT | VK_QUERY_RESULT_WAIT_BIT);
                sh.gpu_ms = float(double(ts[1] - ts[0]) * g.ts_period / 1e6);
                if (r != 1) status("DLSS NR failed (NGX 0x%08X)", r);
            }
            sh.result = r;
        }
        sh.helper_ms = std::chrono::duration<float, std::milli>(std::chrono::steady_clock::now() - t0).count();
        MemoryBarrier();
        sh.seq_resp = seq;
        last = seq;
        idle_since = std::chrono::steady_clock::now();
    }
    vkDeviceWaitIdle(g.dev);
    caller_release();
    caller_shutdown(g.dev);
    sh.state = NITID_DLSS5_EXITED;
    return 0;
}
