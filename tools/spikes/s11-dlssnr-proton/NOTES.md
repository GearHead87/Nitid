# S11: Does DLSS Neural Rendering ("DLSS 5", NGX feature 18) run under Proton, through Vulkan?

- **Result:** ✅ **yes, under every Proton installed.** A small Windows test program calls
  `nvngx_dlssnr.dll` through its **Vulkan** functions. 16 Sintel frames went through with history kept.
  The time per frame was the same under all six Protons, and the output was **bit-identical** between them.
  - **Speed:** 1080p takes **3.8 ms** on the GPU (4.4 ms round trip including upload and download); 4K takes **12.5 ms** (14 ms).
  - **Styles:** style and intensity visibly change the picture. `Sharpness` is never read by the DLL.
- **Date:** 2026-11-29
- **Versions:** driver 620.73.04, RTX 5080, `nvngx_dlssnr.dll` 310.8.0 (sha256 `8270b350cd82de5c…`).
  Protons: Proton 10.0 (10.0-4b), Proton 11.0 (11.0-2e), Proton Experimental (2026-11-12),
  GE-Proton10-34, GE-Proton11-12, cachyos-11.0-20261015-slr. Proton Hotfix is not installed (empty folder).
- **How to run:** `tools/spikes/s11-dlssnr-proton/build.sh` (MinGW, in the nitid-build Docker image), then
  `tools/spikes/s11-dlssnr-proton/run.sh [proton name...]`
- **Full output:** [output-2026-11-29.md](output-2026-11-29.md)

## The DLL

- **Source.** The DLL is not in any NVIDIA SDK and is not on this PC. It came from
  [huggingface.co/Bandukids/DLSS-Runtimes](https://huggingface.co/Bandukids/DLSS-Runtimes), the copy the user pointed to.
- **What it is.** According to that page it is the 310.8.0 build from an *NBA 2K27* development build, patched by modders so it
  also runs on RTX 30/40 (not needed on this RTX 50).
- **Size and hash.** 165,840,496 bytes, sha256 `8270b350cd82de5ce89806872cdd6b6a9249b80836b91bbeb3573470744cc206`.
- **Storage.** Kept outside the repo: first in `~/.local/share/nitid-untrusted/dlssnr-hf-310.8.0/`, since 0.6.0 only in
  `~/.local/share/nitid/dlss5/` (where `nitid-setup-dlss5` installs it). **It is never committed or redistributed.**
- **Exports.** It has the full NGX function set for D3D11, D3D12, CUDA **and Vulkan**.
- **Imports.** It imports only Windows system DLLs: KERNEL32, USER32, ADVAPI32 and VERSION. There are no network DLLs. At run time it loads crypt DLLs (to check
  signatures), `nvapi64.dll` (Proton's DXVK-NVAPI) and `vulkan-1.dll` (winevulkan).

## Method

- **Two programs, built with MinGW in the release image.** The image now has `g++-mingw-w64-x86-64-posix`.
  - `s11-dlssnr.exe` creates a Vulkan 1.3 device on the RTX 5080 with the four extensions NGX needs (`VK_NVX_binary_import`,
    `VK_NVX_image_view_handle`, `VK_KHR_push_descriptor`, `VK_KHR_buffer_device_address`) and all core features enabled.
    It uploads each frame, runs DLSS NR, and downloads the result. Timestamps bracket the evaluate call.
  - `nvngx.dll` is **our own module**. It loads `nvngx_dlssnr.dll` and makes every call into it.
- **Calls made:**
  1. `NVSDK_NGX_VULKAN_Init_Ext(app id 0x0876232C, data dir, instance, physical device, device, API 0x15)`
  2. `NVSDK_NGX_VULKAN_CreateFeature(cb, 18, params)`
  3. `NVSDK_NGX_VULKAN_EvaluateFeature` per frame
  4. `ReleaseFeature`, then `Shutdown1`
- **Parameter object.** Ours. It mimics the MSVC layout of `NVSDK_NGX_Parameter`, a hand-built table of 17 functions
  in MSVC's order (reverse within each overload group), and records every name the DLL asks for.
- **Input.** Sintel trailer from 0:14 (a face close-up; NR has a skin model), 16 frames, 1920x1080 RGBA8. No motion vectors
  (zero image) and no depth. Reset on frame 0.
- **Written from scratch.** Based on facts collected in [S10](../s10-dlssnr-linux/NOTES.md) and on reading how Veyra (GPL-3.0)
  and DLSSNR-Video (AGPL-3.0) call the DLL: export signatures, the app id, parameter names. None of their code is copied.

## The caller check (what it took)

- **The check.** `nvngx_dlssnr.dll` only accepts calls that come from a module called `nvngx.dll`. Other projects patch the DLL's
  import table so Windows *lies* about the caller's name. Here the caller really is called `nvngx.dll`, so no lie is needed.
- **First attempt.** `CreateFeature` returned `0xBAD00002` (PlatformError). The DLL's own log (its `OutputDebugStringA`
  lines, captured with `S11_TRACE=1`) said: `NVSDK_NGX_VULKAN_CreateFeature: Error: Not called from NGX runtime - ...\s11-dlssnr.exe`.
  - **Cause.** The DLL finds the caller from the **return address**. GCC's `-O2` had turned `return g_create(...)` into a
    tail jump, so the return address was in the exe. `Init_Ext` passed because its call was not a tail call.
  - **Fix.** Build our `nvngx.dll` with `-fno-optimize-sibling-calls`. After that every call succeeded under every Proton.
- **Leftover diagnostics.** The diagnostic hooks stay in `shim.cpp` and are off unless `S11_TRACE=1` (call trace and DLL log) or
  `S11_NAME=1` (report a bare "nvngx.dll" name, which turned out to be unnecessary). They patch only the DLL's
  own import table.

## Results (1920x1080, 16 frames)

| Proton | Init | Create (18) | Median GPU / frame | Median round trip |
|---|---|---|---|---|
| Proton 10.0 | ✅ | ✅ 91 ms | 3.82 ms | 4.38 ms |
| Proton 11.0 | ✅ | ✅ 87 ms | 3.82 ms | 4.35 ms |
| Proton Experimental | ✅ | ✅ 93 ms | 3.82 ms | 4.36 ms |
| cachyos-11.0-20261015 | ✅ | ✅ 110 ms | 3.82 ms | 4.39 ms |
| GE-Proton10-34 | ✅ | ✅ 106 ms | 3.82 ms | 4.43 ms |
| GE-Proton11-12 | ✅ | ✅ 136 ms | 3.82 ms | 4.40 ms |

- **Matching output.** The output from Proton 10.0 and GE-Proton11-12 is bit-identical (sha256 `a5b0c62ed55e…`).
- **Size.** 4K (3840x2160, Proton 10.0) takes a median of **12.47 ms** on the GPU and 14.0 ms round trip. That is about 3.3x the time for 4x the pixels.

### Settings (Proton 10.0, frame 15, PSNR against the input)

Higher PSNR means closer to the input. It only shows how strongly the picture is changed, not whether it looks better.

| Style | Intensity | GPU | PSNR vs input |
|---|---|---|---|
| 0 default | 1.0 | 3.82 ms | 32.4 dB |
| 1 natural | 1.0 | 3.89 ms | 32.6 dB |
| 2 cinematic | 1.0 | 3.88 ms | 32.1 dB |
| 0 default | 0.5 | 3.84 ms | 38.4 dB |

![before / after](crop-before-after.jpg)

Left: input. Right: DLSS NR default. The skin looks more natural with fine pore detail, and the colour is more neutral than the warm
grade in the input.

![styles](crop-styles.jpg)

Left to right: input, default, natural, cinematic, default at intensity 0.5.

### Parameters the DLL read

Names marked `!` were asked for but not set by us.

- **Read when the feature is created:**
  - `DLSSNR.Width/Height`, `DLSSNR.Style` (uint), `DLSSNR.Intensity`, `DLSSNR.LocalToneStrength`,
    `DLSSNR.LocalStructureStrength`, `DLSSNR.SkinStructureStrength` (float), `DLSSNR.UseAutoMask`, `DLSSNR.Hint.Render.Preset` (int)
  - `DLSSNR.ScalingRatio`, `CreationNodeMask`, `VisibilityNodeMask`
- **Read every frame:**
  - `DLSSNR.Color/Output/MVec/Depth` and their sub-rectangles, `DLSSNR.MVecScaleX/Y`, `DLSSNR.DepthInverted`
  - `DLSSNR.Enabled`, `DLSSNR.Reset`, `DLSSNR.UICorrection`
  - Optional, not set (`!`): `DLSSNR.ControlMask`, `UI`, `UIAlpha`, `Backbuffer`, `BidirectionalDistortionField`,
    `DLSS.Indicator.Invert.X/Y.Axis`
- **Never read:** `Sharpness`, `Feature_Flags`, `PerfQualityValue`, the exposure values, `DLSSNR.Upscaling`, `DLSSNR.Scale`.

## What this means for Nitid 0.6

- **Feasibility.** DLSS 5 is usable through a helper process under any of the user's Protons. Vulkan is used all the way through, so vkd3d (D3D12) is not needed.
- **Cost.** 3.8 ms per 1080p frame is fine for 60 fps and higher. At 4K, 12.5 ms leaves room only up to about 60–70 fps of real frames.
  Frame generation after DLSS NR then fills the screen's refresh rate.
- **Settings to offer.** Style (default, natural, cinematic) and intensity. Tone, structure and skin are also read and can be
  added later. Changing any of them means creating the feature again, which takes about 90 ms. Sharpness is dropped because the DLL ignores it.
- **Next.** [S12](../s12-dlssnr-transport/NOTES.md): moving frames between Nitid and the helper process (shared memory vs dma-buf).
