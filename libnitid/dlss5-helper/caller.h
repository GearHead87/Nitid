#pragma once
// The DLSS 5 helper's caller module: our own DLL, built under the name nvngx.dll, that loads nvngx_dlssnr.dll and
// makes every call into it. nvngx_dlssnr.dll accepts calls only from a module of that name and finds the caller
// from the return address (spike S11), so this file is built without tail calls (-fno-optimize-sibling-calls).
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

extern "C" {

struct CallerImage {
    VkImage image;
    VkImageView view;
    VkFormat format;
    unsigned width, height;
};

// Read by DLSS NR when the feature is created (changing them means creating it again).
struct CallerTuning {
    unsigned style;  // 0 default, 1 natural, 2 cinematic
    float intensity, local_tone, local_structure, skin_structure;
};

struct CallerEval {
    CallerImage color, output, motion;  // motion.image == VK_NULL_HANDLE: no motion vectors
    unsigned reset;
};

// Up to CALLER_MAX_FEATURES effects at once (DLSS 5 layers), each its own NGX feature with its own history; `slot`
// picks one. Results are NGX codes (1 = success, 0xBAD000xx = failure); 0 = this module failed (caller_error()).
#define CALLER_MAX_FEATURES 4
typedef unsigned (*PFN_caller_load)(const wchar_t* dll_path);
typedef unsigned (*PFN_caller_init)(const wchar_t* data_dir, VkInstance, VkPhysicalDevice, VkDevice);
typedef unsigned (*PFN_caller_create)(VkCommandBuffer, unsigned slot, unsigned w, unsigned h, const CallerTuning*);
typedef unsigned (*PFN_caller_evaluate)(VkCommandBuffer, unsigned slot, const CallerEval*);
typedef unsigned (*PFN_caller_release)(unsigned slot);  // slot >= CALLER_MAX_FEATURES: all
typedef unsigned (*PFN_caller_shutdown)(VkDevice);
typedef const char* (*PFN_caller_error)(void);
}
