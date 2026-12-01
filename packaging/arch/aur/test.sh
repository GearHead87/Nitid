#!/usr/bin/env bash
# Builds the AUR packages and installs them into a clean Arch Linux, all in Docker: nothing is installed on this
# machine and no password is needed. The release workflow runs the same two steps before publishing to the AUR.
#
#   packaging/arch/aur/test.sh <out dir> [--source FILE] [--tarball FILE]
#
# The version is the one in CMakeLists.txt. Without --source / --tarball the packages download that release from
# GitHub (so: after it is published). Before that, pass local files:
#   --source FILE    a source archive like GitHub's (top folder Nitid-<version>), e.g.
#                    git archive --prefix=Nitid-<version>/ -o FILE HEAD
#   --tarball FILE   a release tarball (packaging/linux/docker-build.sh)
# Builds in the nitid-build:arch image (packaging/arch/docker-build.sh makes it) and the Docker volume
# nitid-aur-work; the install test in a throwaway archlinux:latest container.
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
out=$(realpath -m "${1:?usage: test.sh <out dir> [--source FILE] [--tarball FILE]}")
shift
mounts=()
while [ $# -gt 0 ]; do
  case "$1" in
    --source) mounts+=(-v "$(realpath "$2"):/in/source.tar.gz:ro"); shift 2 ;;
    --tarball) mounts+=(-v "$(realpath "$2"):/in/tarball.tar.gz:ro"); shift 2 ;;
    *) echo "unknown option $1" >&2; exit 2 ;;
  esac
done
version=$(sed -nE 's/^project\(nitid_superbuild VERSION ([0-9.]+).*/\1/p' "$repo/CMakeLists.txt")
rm -rf "$out" && mkdir -p "$out"

echo ">> building the AUR packages for Nitid $version (nitid-build:arch)"
docker run --rm \
  -v "$repo:/src:ro" -v nitid-aur-work:/work -v "$out:/out" "${mounts[@]}" \
  -e HOST_UID="$(id -u)" -e HOST_GID="$(id -g)" \
  nitid-build:arch /src/packaging/arch/aur/build-packages.sh "$version" /work/aur /out

echo ">> installing them into a clean Arch Linux (archlinux:latest)"
docker run --rm --pull always -v "$repo:/src:ro" -v "$out:/pkgs:ro" \
  archlinux:latest /src/packaging/arch/aur/install-test.sh "$version" /pkgs
