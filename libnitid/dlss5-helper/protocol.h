#pragma once
// Nitid <-> DLSS 5 helper: the shared control block (plain C, used by both the Linux side and the Windows helper).
//
// DLSS Neural Rendering ("DLSS 5", NGX feature 18) only exists as a Windows DLL (spikes S10, S11), so it runs in a
// small Windows program, nitid-dlss5-helper.exe, under Proton. Nitid creates a file in /dev/shm, starts the helper
// with its path, and both map it. The file holds this header, then room for one input and one
// output frame.
//
// Layers (0.7+): up to NITID_DLSS5_MAX_LAYERS DLSS NR effects run one after another on the GPU inside the helper,
// each with its own model settings and history. After each layer a mix keeps a chosen part of what it changed
// (mix.comp); the result is the next layer's input. One round trip per frame, whatever the number of layers.
//
// One request at a time: Nitid writes the input frame at NITID_DLSS5_FRAME_OFFSET and the request fields, then
// increments `seq_req`; the helper runs DLSS NR, writes the output frame right after the input (at
// NITID_DLSS5_FRAME_OFFSET + max_width * max_height * 4), sets `result` and then `seq_resp = seq_req`. Both sides
// wait by yielding; the helper sleeps after a second without requests.
//
// Neither side copies frames on the CPU: the helper maps the file's pages into its GPU (VK_EXT_external_memory_host)
// and Nitid's CUDA registers them for DMA. Sharing GPU memory directly is not possible under Proton (spike S12).
#include <stdint.h>

#define NITID_DLSS5_MAGIC 0x3553534Cu /* "LSS5" */
#define NITID_DLSS5_VERSION 2u
#define NITID_DLSS5_FRAME_OFFSET 65536u /* first byte of the input frame */
#define NITID_DLSS5_MAX_LAYERS 4

enum {
    NITID_DLSS5_STARTING = 0,
    NITID_DLSS5_READY = 1,   /* initialised, waiting for requests */
    NITID_DLSS5_FAILED = 2,  /* gave up, see message */
    NITID_DLSS5_EXITED = 3,
};

typedef struct NitidDlss5Layer {
    uint32_t enabled;        /* 0: skipped (its effect is kept, and its history restarts when it is back) */
    /* model settings, read when the effect is created (changing one re-creates this layer's effect, ~0.1 s) */
    uint32_t style;          /* 0 default, 1 natural, 2 cinematic */
    float intensity;         /* 0..1 (1 = the model's full effect) */
    float local_tone;        /* 0..1 local light and shade (1 = the model's default) */
    float local_structure;   /* 0..1 local detail (1 = the model's default) */
    float skin_structure;    /* 0..2 skin detail; < 0: the same as local_structure (default) */
    /* mix, every frame: input + strength * (light * brightness change + colour * colour change); 1, 1, 1 = as is */
    float strength, light, colour;
} NitidDlss5Layer;

typedef struct NitidDlss5Shared {
    /* set by Nitid before starting the helper */
    uint32_t magic, version;
    int32_t nitid_pid;       /* the helper exits when this Linux process is gone */
    uint32_t max_width, max_height;
    uint64_t file_size;

    /* set by the helper */
    volatile uint32_t state;
    int32_t helper_pid; /* the helper's Linux process id */
    uint32_t host_import; /* 1: the GPU reads/writes the file directly; 0: through a staging copy */
    char gpu_name[128];
    char message[512]; /* failure reason, or a short status line */

    /* request (Nitid) */
    uint32_t width, height;  /* RGBA8, tightly packed rows */
    uint32_t reset;          /* forget history (first frame, seek, scene cut) */
    uint32_t layer_count;    /* 1..NITID_DLSS5_MAX_LAYERS; layers past it are released */
    NitidDlss5Layer layers[NITID_DLSS5_MAX_LAYERS];
    volatile uint32_t quit;  /* the helper exits */
    volatile uint32_t seq_req;

    /* response (helper) */
    uint32_t result;  /* NGX result: 1 = success */
    float gpu_ms;     /* GPU time of all layers (models and mixes) */
    float layer_gpu_ms[NITID_DLSS5_MAX_LAYERS]; /* per layer (0: skipped) */
    float helper_ms;  /* time in the helper for the whole request */
    uint32_t created; /* bit i: the request (re)created layer i's effect (size or its model settings changed) */
    volatile uint32_t seq_resp;
} NitidDlss5Shared;
