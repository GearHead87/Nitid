#!/usr/bin/env bash
# Builds Nitid from source on Arch Linux against the distro's libraries and checks it: compile everything (engine,
# DLSS module, DLSS 5 helper, nitid, nitid-cli, nitid-qt against Arch's Qt, unit tests), run the unit tests, start both programs, and build the apps
# standalone against the installed engine.
#
#   packaging/arch/build-source.sh <work dir>
#
# Runs in the Arch build image (packaging/arch/docker-build.sh), locally and in GitHub Actions. Makes no tarball:
# the release tarball stays the Ubuntu build (packaging/linux), which runs on every distro.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
source "$repo/packaging/linux/versions.env"   # the pinned NVIDIA SDK commits
work=$(realpath -m "${1:?usage: build-source.sh <work dir>}")
mkdir -p "$work"

export PATH="/opt/cuda/bin:$PATH" CUDA_PATH=/opt/cuda
# nvcc's host compiler: what Arch's cuda package sets (normally /usr/bin/g++)
ccbin=$(sed -nE "s/^export NVCC_CCBIN='?([^']*)'?$/\1/p" /etc/profile.d/cuda.sh 2>/dev/null || true)
[ -n "$ccbin" ] && export NVCC_CCBIN="$ccbin"

version=$(sed -nE 's/^project\(nitid_superbuild VERSION ([0-9.]+).*/\1/p' "$repo/CMakeLists.txt")
echo ">> Nitid $version, Arch Linux build from source"
echo "   gcc $(gcc -dumpfullversion), nvcc $(nvcc --version | grep -oP 'release \K[0-9.]+'), cmake $(cmake --version | head -1 | cut -d' ' -f3),"
echo "   FFmpeg (libavcodec $(pkg-config --modversion libavcodec)), SDL $(pkg-config --modversion sdl3), Vulkan headers $(pacman -Q vulkan-headers | cut -d' ' -f2),"
echo "   CLI11 $(pacman -Q cli11 | cut -d' ' -f2), Qt $(pacman -Q qt6-declarative | cut -d' ' -f2), MinGW $(x86_64-w64-mingw32-g++ -dumpversion)"

# --- NVIDIA SDK headers (VFX) and DLSS SDK, pinned commits: sets $vfx_inc and $dlss_sdk -------------------
source "$repo/packaging/linux/fetch-nvidia-sdks.sh"

# --- build + unit tests -------------------------------------------------------------------------------------
# No NVIDIA driver here, only CUDA's link stub: linking the programs checks libnitid's libcuda.so.1 too.
stub_dir="$work/cuda-stub"
mkdir -p "$stub_dir"
ln -sf /opt/cuda/lib64/stubs/libcuda.so "$stub_dir/libcuda.so.1"
build="$work/build"
prefix="$work/prefix"
cmake -S "$repo" -B "$build" -G Ninja \
  -DCMAKE_BUILD_TYPE=RelWithDebInfo \
  -DCMAKE_EXE_LINKER_FLAGS="-Wl,-rpath-link,$stub_dir" \
  -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DNITID_VFX_INCLUDE_DIR="$vfx_inc" -DNITID_VFX_RUNTIME_DIR= \
  -DNITID_DLSS_SDK_DIR="$dlss_sdk" -DNITID_DLSS_SDK_VERSION="$DLSS_SDK_VERSION" -DNITID_DLSS_RUNTIME_DIR= \
  -DNITID_DLSS5_DEV_HELPER_DIR= \
  -DNITID_BUILD_QT=ON -DNITID_REQUIRE_QT=ON \
  -DNITID_BUILD_TESTS=ON
cmake --build "$build"
[ -f "$build/libnitid/libnitid-dlss.so" ] || { echo "the DLSS module was not built" >&2; exit 1; }
[ -f "$build/libnitid/dlss5/nitid-dlss5-helper.exe" ] || { echo "the DLSS 5 helper was not built (MinGW?)" >&2; exit 1; }
ctest --test-dir "$build" --output-on-failure

# --- the programs start (no GPU here: the CUDA stub stands in for the driver) --------------------------------
run() { LD_LIBRARY_PATH="$stub_dir" "$@"; }
echo ">> start check"
echo "   nitid $(run "$build/apps/nitid/nitid" --version), nitid-cli $(run "$build/apps/nitid-cli/nitid-cli" --version), nitid-qt $(run "$build/apps/nitid-qt/nitid-qt" --version)"
run "$build/apps/nitid-qt/nitid-qt" --help >/dev/null
run "$build/apps/nitid/nitid" --help >/dev/null
run "$build/apps/nitid/nitid" --keys >/dev/null
run "$build/apps/nitid-cli/nitid-cli" --help >/dev/null

# --- the apps built standalone against the installed engine (find_package(libnitid)) -------------------------
echo ">> standalone app builds"
rm -rf "$prefix"
cmake --install "$build" >/dev/null
for app in nitid nitid-cli nitid-qt; do
  cmake -S "$repo/apps/$app" -B "$work/standalone-$app" -G Ninja -DCMAKE_PREFIX_PATH="$prefix" \
    -DCMAKE_EXE_LINKER_FLAGS="-Wl,-rpath-link,$stub_dir" >/dev/null
  cmake --build "$work/standalone-$app" >/dev/null
  echo "   $app: $(LD_LIBRARY_PATH="$stub_dir:$prefix/lib" "$work/standalone-$app/$app" --version)"
done
echo ">> Arch Linux build passed"
