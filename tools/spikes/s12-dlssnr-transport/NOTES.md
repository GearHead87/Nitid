# S12: How do frames get between Nitid and the DLSS 5 helper under Proton, and what does it cost?

- **Result:** ✅ **a shared file in `/dev/shm` costs 0.8 ms per 1080p frame and 2.5 ms per 4K frame** for the whole
  trip from CUDA memory to the helper and back.
  - Neither side copies on the CPU: the helper maps the file's pages straight into its Vulkan device
    (`VK_EXT_external_memory_host`), and Nitid's CUDA registers the same pages for DMA.
  - ❌ **Sharing GPU memory directly is not possible under any of the user's Protons.**
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, kernel 7.3.5, RTX 5080, GE-Proton11-12 (also Proton 10.0 and 11.0 for the GPU
  transport check), `nvngx_dlssnr.dll` 310.8.0
- **How to run:** `tools/spikes/s12-dlssnr-transport/run.sh [proton name]`. It builds the helper and the client.
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## What was tested

- **The real helper.** This is the helper Nitid 0.6 will use: [`libnitid/dlss5-helper/`](../../../libnitid/dlss5-helper/).
  - `protocol.h`: the shared control block.
  - `helper.cpp`: `nitid-dlss5-helper.exe`.
  - `caller.cpp`: our `nvngx.dll` from S11, cleaned up.
  - Build: `build.sh`, which uses MinGW, or the build image if MinGW isn't installed.
- **[`client.cpp`](client.cpp) stands in for Nitid:**
  1. Creates the shared file and starts the helper with `proton run`.
  2. Keeps the frames in CUDA memory.
  3. Per frame: copies the frame to the helper, raises `seq_req`, waits with `sched_yield` until `seq_resp` matches, then copies the result back into CUDA memory.
  4. Times the whole trip.
- **The helper's side:**
  - It waits by yielding (`SwitchToThread`). After a second without requests it sleeps 1 ms at a time.
  - It exits when told to, or when Nitid's process disappears (`Z:\proc\<pid>`, checked twice a second).
- **Input.** Sintel 0:14, 32 frames, 1080p and the same frames scaled to 4K. Reset on the first frame.

## Results

Medians over frames 1–31 (frame 0 creates the effect):

| Size | Transport | Round trip | In the helper | DLSS NR (GPU) | Transport cost |
|---|---|---|---|---|---|
| 1920x1080 | shared file | **4.63 ms** | 4.32 ms | 3.86 ms | **0.77 ms** |
| 1920x1080 | (GPU asked, fell back) | 4.71 ms | 4.40 ms | 3.86 ms | 0.85 ms |
| 3840x2160 | shared file | **14.86 ms** | 13.69 ms | 12.35 ms | **2.51 ms** |
| 3840x2160 | (GPU asked, fell back) | 14.87 ms | 13.71 ms | 12.37 ms | 2.51 ms |

- **Repeats.** Two more 1080p runs gave 4.63 and 4.69 ms round trip, with a transport cost of 0.78 and 0.83 ms.
- **Start and stop.** The helper starts and is ready in 0.7–0.8 s (Proton start, Vulkan, DLSS init) and stops in 30 ms.
- **Same output as S11.** The first 16 output frames are bit-identical to S11's (sha256 `a5b0c62ed55e…`), so the cleaned-up
  caller sets everything the DLL reads. S11 also set some names the DLL ignores; dropping them changed nothing.
- **Crash safety.** When the client was killed with `kill -9` mid-run, the helper was gone 0.1 s later.
  - Killed and failed runs did leave their `/dev/shm/nitid-*` file behind.
  - **Nitid will delete the file as soon as the helper reports ready.** Both mappings stay valid after that.

### Shared GPU memory: not available

- **What was tried.** The helper allocates exportable memory (`VK_KHR_external_memory_win32`) and gets an NT handle. It then asks Wine for the
  Linux fd behind it (`wine_server_handle_to_fd`), so Nitid could take the fd with `pidfd_getfd` and map it in CUDA.
- **What happened.** Wine does not give out the fd:

| Proton | `wine_server_handle_to_fd` |
|---|---|
| GE-Proton11-12, Proton 11.0 | `0xC0000024` (object type mismatch): the handle is a D3DKMT shared object with no fd |
| Proton 10.0 | `0xC00000CB` |

- **Why it doesn't matter.** The shared file already costs only 0.8 ms at 1080p, and at most about 2 ms could be saved at 4K. Getting the fd would mean
  depending on Wine's private D3DKMT details. Not worth it now.
  - **Planned:** the GPU transport attempt will be removed from the helper when it is built into Nitid; this commit keeps it as the record of the test.

## What this means for Nitid 0.6

- **Total cost of DLSS 5** in Nitid's pipeline per real frame: about **4.6 ms at 1080p** and **15 ms at 4K**.
  - 1080p: fine up to about 200 fps of real frames.
  - 4K: about 65 fps of real frames, enough for 24/30/60 fps video, with frame generation filling the screen's refresh rate.
- **Where to run it.** It runs on the pipeline thread like the other effects. The round trip blocks that thread, which is fine because the
  render-ahead queue absorbs it.
- **Next.** Build it into Nitid (0.6 step 1): find Proton, start the helper, the Enhance stage, fall back cleanly when anything is
  missing, `nitid-setup-dlss5`.
