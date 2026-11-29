#pragma once
// S11: interface between the test program and its caller module.
//
// nvngx_dlssnr.dll only accepts calls coming from a module named "nvngx.dll" (it asks Windows which module the
// call came from). So every call into it is made from a small DLL of ours that really is called nvngx.dll
// (shim.cpp); the test program (main.cpp) does the Vulkan work and calls these functions.
#define VK_NO_PROTOTYPES
#include <vulkan/vulkan.h>

extern "C" {

struct ShimImage {
    VkImage image;
    VkImageView view;
    VkFormat format;
    unsigned width, height;
};

// The settings DLSS NR reads when the feature is created.
struct ShimTuning {
    unsigned style;      // 0 default, 1 natural, 2 cinematic
    unsigned preset;     // DLSSNR.Hint.Render.Preset
    unsigned auto_mask;  // DLSSNR.UseAutoMask
    float intensity, local_tone, local_structure, skin_structure;
};

struct ShimEval {
    ShimImage color, output, motion;  // motion.image == VK_NULL_HANDLE: no motion vectors
    unsigned reset;
    float sharpness;
};

// All return an NGX result code (1 = success, 0xBAD000xx = failure); 0 = the shim itself failed (see shim_error).
typedef unsigned (*PFN_shim_load)(const wchar_t* dll_path);
typedef unsigned (*PFN_shim_init)(const wchar_t* data_dir, VkInstance, VkPhysicalDevice, VkDevice, unsigned api_version);
typedef unsigned (*PFN_shim_create)(VkCommandBuffer, unsigned w, unsigned h, const ShimTuning*);
typedef unsigned (*PFN_shim_evaluate)(VkCommandBuffer, const ShimEval*);
typedef unsigned (*PFN_shim_release)(void);
typedef unsigned (*PFN_shim_shutdown)(VkDevice);
typedef const char* (*PFN_shim_error)(void);
typedef const char* (*PFN_shim_param_log)(void);  // the parameter names the DLL read, with their types
typedef const char* (*PFN_shim_trace)(void);  // diagnostics (S11_TRACE=1)
}
