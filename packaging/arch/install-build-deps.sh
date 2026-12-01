#!/usr/bin/env bash
# Installs the packages needed to build Nitid from source on Arch Linux, all from Arch's own repositories (the
# newest compiler, CUDA, Vulkan headers, FFmpeg, SDL3, CLI11). Used by the Arch build image
# (packaging/arch/Dockerfile), which both the local build and GitHub Actions use. Run as root.
#
# Unlike the release tarball (packaging/linux: Ubuntu 24.04, FFmpeg / SDL3 / CLI11 built and bundled), this build
# uses the distro's libraries, the way an Arch package would.
set -euo pipefail

pacman -Syu --noconfirm --needed \
  base-devel git cmake ninja pkgconf \
  cuda \
  vulkan-headers vulkan-icd-loader \
  ffmpeg sdl3 cli11 libass fontconfig soundtouch \
  qt6-base qt6-declarative qt6-wayland \
  libpipewire dbus zlib \
  mingw-w64-gcc \
  nvidia-utils namcap pacman-contrib
# cuda: nvcc for Nitid's PTX kernels and the driver API link stub (the image has no GPU).
# qt6-base, qt6-declarative: nitid-qt (Qt Quick).
# mingw-w64-gcc: the DLSS 5 helper is a small Windows program that runs under Proton.
# nvidia-utils, namcap, pacman-contrib: building and checking the AUR packages (packaging/arch/aur): their
#   dependencies, and the tools (namcap checks packages, updpkgsums fills in checksums). No GPU in the image: the
#   driver's libraries are only linked against and loaded, never used.

# Keep the image small: CUDA's math libraries (cuBLAS, cuFFT, ... ~4 GB) are not used by Nitid (it needs nvcc, the
# headers, cudart for CMake's FindCUDAToolkit, and the driver stub in lib/stubs), and the package cache (~3.4 GB).
find /opt/cuda/targets/x86_64-linux/lib -maxdepth 1 -type f \( -name 'libcublas*' -o -name 'libcufft*' \
  -o -name 'libcusparse*' -o -name 'libcusolver*' -o -name 'libnpp*' -o -name 'libcurand*' -o -name 'libnvjpeg*' \
  -o -name 'libcufile*' -o -name 'libnvblas*' -o -name 'libnvJitLink*' -o -name 'libnvrtc*' \) -delete
rm -rf /var/cache/pacman/pkg/*
