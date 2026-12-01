# Third-party software in Nitid releases

Nitid itself is under the MIT license (`share/doc/nitid/LICENSE`). The Linux release tarball includes, or is built
with, the following software. Their license texts are in `share/doc/nitid/licenses/`.

| Component | Version | License | How it is used |
|---|---|---|---|
| [FFmpeg](https://ffmpeg.org) (libavformat, libavcodec, libavutil, libswscale, libswresample) | 9.1 | LGPL 2.1 or later | Bundled as unmodified shared libraries in `lib/`, built with `--disable-gpl --disable-nonfree` (decoding with NVDEC; encoding only with NVENC, which FFmpeg opens from the NVIDIA driver at run time) |
| [SDL](https://libsdl.org) | 3.4.20 | zlib | Bundled as a shared library in `lib/` |
| [Qt](https://www.qt.io) (Core, Gui, DBus, Qml, Quick, Quick Controls, Quick Dialogs, Quick Layouts, Wayland client, xcb platform) | 6.12.1 | LGPL 3.0 (`licenses/Qt/`; the third-party code Qt bundles, e.g. HarfBuzz, PCRE2, under their own licenses in the same folders) | Bundled as unmodified shared libraries in `lib/`, its plugins and QML modules in `lib/qt6/`; used by `nitid-qt` |
| [libass](https://github.com/libass/libass) | 0.17.4 | ISC | Bundled as a shared library in `lib/`: draws text subtitles (0.11) |
| [FriBidi](https://github.com/fribidi/fribidi) | 1.0.16 | LGPL 2.1 or later | Bundled as an unmodified shared library in `lib/` (libass's right-to-left text) |
| [HarfBuzz](https://github.com/harfbuzz/harfbuzz) | 11.2.1 | MIT ("Old MIT") | Bundled as a shared library in `lib/` (libass's text shaping) |
| [SoundTouch](https://www.surina.net/soundtouch/) | 2.4.1 | LGPL 2.1 or later | Bundled as an unmodified shared library in `lib/`: changes the sound's tempo at other playback speeds, keeping its pitch (0.12) |
| [Dear ImGui](https://github.com/ocornut/imgui) | 1.93.0 | MIT | Compiled into `nitid` (on-screen controls) |
| [CLI11](https://github.com/CLIUtils/CLI11) | 2.7.2 | BSD 3-Clause | Header-only, compiled into the programs |
| [nv-codec-headers](https://github.com/FFmpeg/nv-codec-headers) | 12.2.72.0 | MIT | Headers compiled into FFmpeg (loads NVIDIA's decoder from the driver) |
| [AMD FidelityFX FSR 1](https://github.com/GPUOpen-Effects/FidelityFX-FSR) | 1.0 (2021-06-29) | MIT | EASU and RCAS shader code ported to CUDA, compiled into libnitid |
| [NVIDIA Image Scaling](https://github.com/NVIDIAGameWorks/NVIDIAImageScaling) | 1.0.3 | MIT | `NIS_Config.h` compiled into libnitid; the NVScaler shader ported to CUDA |
| [NVIDIA Maxine VFX SDK headers](https://github.com/NVIDIA-Maxine/Maxine-VFX-SDK) | see `packaging/linux/versions.env` | MIT | C headers compiled into libnitid |
| [NVIDIA DLSS SDK](https://github.com/NVIDIA/DLSS) (headers + `libnvsdk_ngx.a`) | 310.9.16 | NVIDIA RTX SDKs license (`licenses/DLSS-SDK/LICENSE.txt`) | Compiled into the separate DLSS module `lib/libnitid-dlss.so` only, which libnitid loads at run time; not part of libnitid |

**FFmpeg source:** the bundled libraries are built unchanged from
<https://ffmpeg.org/releases/ffmpeg-9.1.tar.xz> with the configure options in
`packaging/linux/build-deps.sh` of the Nitid source for this release. You may replace them with your own build
of a compatible FFmpeg version.

**Qt source:** the bundled Qt libraries are built unchanged from Qt's source packages
(<https://download.qt.io/official_releases/qt/6.12/6.12.1/submodules/>: qtbase, qtshadertools, qtdeclarative,
qtwayland) with the options in `packaging/linux/build-deps.sh` of the Nitid source for this release. They are shared
libraries found through `bin/qt.conf` and RPATH; you may replace them with your own build of a compatible Qt.

**Not included: the NVIDIA VFX runtime.** Nitid's AI upscaling and frame generation use NVIDIA's VFX runtime
(the `nvidia-vfx` package), which is NVIDIA software under NVIDIA's license. Nitid does not ship it; the
`nitid-setup-vfx` script downloads it from NVIDIA (`pypi.nvidia.com`) after you accept that license.

**Not included: the NVIDIA DLSS runtime** (`libnvidia-ngx-dlss.so`, `libnvidia-ngx-dlssg.so`). Nitid's DLSS
upscaling and DLSS frame generation load NVIDIA's DLSS runtime libraries, NVIDIA software under the NVIDIA RTX SDKs
license. The `nitid-setup-dlss` script downloads them from NVIDIA's DLSS SDK repository on GitHub after you accept
that license. Nitid is not sponsored or endorsed by NVIDIA.

**Not included: DLSS 5** (`nvngx_dlssnr.dll`, NVIDIA DLSS Neural Rendering). NVIDIA has not released it publicly.
Nitid neither ships nor downloads it; `nitid-setup-dlss5` installs a copy you supply, and you are responsible for
having the right to use it. Nitid's DLSS 5 helper (`lib/nitid/dlss5`) is Nitid's own code and runs it under
**Proton** from your Steam installation, which is not part of Nitid either.
