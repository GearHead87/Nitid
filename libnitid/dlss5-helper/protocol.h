#pragma once
// Nitid <-> DLSS 5 helper: the shared control block (plain C, used by both the Linux side and the Windows helper).
//
// DLSS Neural Rendering ("DLSS 5", NGX feature 18) only exists as a Windows DLL (spikes S10, S11), so it runs in a
// small Windows program, nitid-dlss5-helper.exe, under Proton. Nitid creates a file in /dev/shm, starts the helper
// with its path, and both map it. The file holds this header, then (host transport) room for one input and one
// output frame.
//
// One request at a time: Nitid fills in the request fields and the input frame, increments `seq_req`; the helper
// runs DLSS NR, writes the output, sets `result` and then `seq_resp = seq_req`. Waiting is a spin with yields
// (both sides), sleeping after a while without requests.
//
// Transports (`transport`):
//   1 host: frames go through this file (the input at frame_offset, the output after it).
//   2 gpu: the helper allocates two GPU buffers it can export, gets Unix file descriptors for them (in its own
//     process: in_fd / out_fd) and Nitid copies them with pidfd_getfd(helper_pid, fd) and maps them in CUDA.
//     Frames never leave the GPU. `buffers_gen` changes whenever the buffers are reallocated.
#include <stdint.h>

#define NITID_DLSS5_MAGIC 0x3553534Cu /* "LSS5" */
#define NITID_DLSS5_VERSION 1u
#define NITID_DLSS5_FRAME_OFFSET 65536u /* host transport: first byte of the input frame */

enum {
    NITID_DLSS5_STARTING = 0,
    NITID_DLSS5_READY = 1,   /* initialised, waiting for requests */
    NITID_DLSS5_FAILED = 2,  /* gave up, see message */
    NITID_DLSS5_EXITED = 3,
};
enum { NITID_DLSS5_HOST = 1, NITID_DLSS5_GPU = 2 };

typedef struct NitidDlss5Shared {
    /* set by Nitid before starting the helper */
    uint32_t magic, version;
    int32_t nitid_pid;       /* the helper exits when this Linux process is gone */
    uint32_t want_transport; /* NITID_DLSS5_HOST or NITID_DLSS5_GPU */
    uint32_t max_width, max_height;
    uint64_t file_size;

    /* set by the helper */
    volatile uint32_t state;
    int32_t helper_pid; /* the helper's Linux process id */
    uint32_t transport; /* what the helper uses (gpu falls back to host) */
    uint32_t buffers_gen;
    int32_t in_fd, out_fd; /* gpu: descriptors in the helper's process */
    uint64_t buffer_size;  /* gpu: size of each buffer */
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
