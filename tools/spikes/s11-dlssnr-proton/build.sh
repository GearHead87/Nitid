#!/usr/bin/env bash
# S11: builds the Windows test program (s11-dlssnr.exe) and its caller module (nvngx.dll) with MinGW, in the
# release build image (nitid-build:ubuntu-24.04, which has g++-mingw-w64). Output: build-spikes/s11-dlssnr-proton/
set -euo pipefail
root="$(cd "$(dirname "$0")/../../.." && pwd)"
out="$root/build-spikes/s11-dlssnr-proton"
mkdir -p "$out"
docker run --rm -v "$root:/src:ro" -v "$out:/out" -u "$(id -u):$(id -g)" nitid-build:ubuntu-24.04 bash -c '
  set -e
  cd /src/tools/spikes/s11-dlssnr-proton/src
  # Vulkan headers only (no loader to link: the programs load vulkan-1.dll at run time).
  mkdir -p /tmp/inc && ln -sf /usr/include/vulkan /usr/include/vk_video /tmp/inc/
  flags="-std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -isystem /tmp/inc -static -static-libgcc -static-libstdc++"
  # No tail calls: the DLL identifies its caller by the return address, which must be inside nvngx.dll.
  x86_64-w64-mingw32-g++-posix $flags -fno-optimize-sibling-calls -shared -o /out/nvngx.dll shim.cpp
  x86_64-w64-mingw32-g++-posix $flags -o /out/s11-dlssnr.exe main.cpp
'
ls -l "$out"
