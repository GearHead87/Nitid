#!/usr/bin/env bash
# Builds the DLSS 5 helper (nitid-dlss5-helper.exe + its caller module nvngx.dll) with MinGW.
#
#   libnitid/dlss5-helper/build.sh <output dir>
#
# Uses x86_64-w64-mingw32-g++ if installed (Ubuntu: g++-mingw-w64-x86-64-posix, Arch: mingw-w64-gcc), otherwise
# the release build image (nitid-build:ubuntu-24.04, which has it). Needs the Vulkan headers.
set -euo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
out="$(realpath -m "${1:?output dir}")"
mkdir -p "$out"

# The layer mix shader: mix.spv.inc is committed; regenerated here when glslc is installed (Arch: shaderc,
# Ubuntu: glslc) and mix.comp is newer.
if command -v glslc >/dev/null && [ -w "$here" ] && [ "$here/mix.comp" -nt "$here/mix.spv.inc" ]; then
  glslc --target-env=vulkan1.1 -O -mfmt=c -o "$here/mix.spv.inc" "$here/mix.comp"
fi

build() {  # build <compiler> <src dir> <out dir> <vulkan include dir>
  local cxx=$1 src=$2 dst=$3 inc
  inc=$(mktemp -d)
  ln -s "$4/vulkan" "$inc/vulkan"
  [ -d "$4/vk_video" ] && ln -s "$4/vk_video" "$inc/vk_video"
  local flags=(-std=c++20 -O2 -Wall -Wextra -Wno-missing-field-initializers -Wno-cast-function-type
               -isystem "$inc" -static -static-libgcc -static-libstdc++)
  # No tail calls in the caller module: nvngx_dlssnr.dll finds its caller from the return address (spike S11).
  "$cxx" "${flags[@]}" -fno-optimize-sibling-calls -shared -o "$dst/nvngx.dll" "$src/caller.cpp"
  "$cxx" "${flags[@]}" -o "$dst/nitid-dlss5-helper.exe" "$src/helper.cpp"
  rm -rf "$inc"
}

for cxx in x86_64-w64-mingw32-g++-posix x86_64-w64-mingw32-g++; do
  if command -v "$cxx" >/dev/null; then
    build "$cxx" "$here" "$out" "${VULKAN_INCLUDE_DIR:-/usr/include}"
    exit 0
  fi
done

[ -n "${NITID_IN_DOCKER:-}" ] && { echo "MinGW not found" >&2; exit 1; }
docker run --rm -v "$here:/src:ro" -v "$out:/out" -u "$(id -u):$(id -g)" -e NITID_IN_DOCKER=1 \
  nitid-build:ubuntu-24.04 /src/build.sh /out
