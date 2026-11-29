#pragma once
// Nitid <-> DLSS 5 helper: the shared control block (plain C, used by both the Linux side and the Windows helper).
//
// DLSS Neural Rendering ("DLSS 5", NGX feature 18) only exists as a Windows DLL (spikes S10, S11), so it runs in a
// small Windows program, nitid-dlss5-helper.exe, under Proton. Nitid creates a file in /dev/shm, starts the helper
// with its path, and both map it. The file holds this header, then room for one input and one
// output frame.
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
#define NITID_DLSS5_VERSION 1u
#define NITID_DLSS5_FRAME_OFFSET 65536u /* first byte of the input frame */

enum {
    NITID_DLSS5_STARTING = 0,
    NITID_DLSS5_READY = 1,   /* initialised, waiting for requests */
    NITID_DLSS5_FAILED = 2,  /* gave up, see message */
    NITID_DLSS5_EXITED = 3,
};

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
    uint32_t style;          /* 0 default, 1 natural, 2 cinematic */
    float intensity;         /* 0..1 (1 = the model's full effect) */
    float local_tone, local_structure, skin_structure;
    volatile uint32_t quit;  /* the helper exits */
    volatile uint32_t seq_req;

    /* response (helper) */
    uint32_t result;  /* NGX result: 1 = success */
    float gpu_ms;     /* DLSS NR time on the GPU */
    float helper_ms;  /* time in the helper for the whole request */
    uint32_t created; /* the request (re)created the feature (size or settings changed) */
    volatile uint32_t seq_resp;
} NitidDlss5Shared;
