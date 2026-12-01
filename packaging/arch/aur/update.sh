#!/usr/bin/env bash
# Prepares an AUR package for publishing: sets its version, the pinned NVIDIA SDK commits, fills in the checksums
# and writes .SRCINFO. Runs on Arch Linux as a normal user (makepkg, updpkgsums from pacman-contrib); the release
# workflow runs it in the nitid-build:arch image.
#
#   packaging/arch/aur/update.sh <package dir> [nitid version]
#
# nitid and nitid-bin take the Nitid version (pkgrel goes back to 1 when it changes; raise pkgrel by hand in the repo
# for a packaging-only fix). The runtime packages keep their own version, which must match the setup scripts'.
# Sources are downloaded unless a file with the source's name is already in the package dir (local tests put a
# source archive / tarball there before the release exists).
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
dir=$(realpath "${1:?usage: update.sh <package dir> [nitid version]}")
version=${2:-}
source "$repo/packaging/linux/versions.env"
name=$(basename "$dir")
cd "$dir"
die() { echo "update.sh ($name): $*" >&2; exit 1; }
get() { sed -nE "s/^$1=['\"]?([^'\" ]*)['\"]?.*/\1/p" "$2" | head -1; }  # get <var> <file>

case "$name" in
  nitid|nitid-bin)
    [ -n "$version" ] || die "needs the Nitid version"
    [ "$(get pkgver PKGBUILD)" = "$version" ] || sed -i -E "s/^pkgver=.*/pkgver=$version/; s/^pkgrel=.*/pkgrel=1/" PKGBUILD
    ;;
  nitid-vfx-runtime)
    [ "$(get pkgver PKGBUILD)" = "$(get VFX_VERSION "$repo/packaging/linux/nitid-setup-vfx")" ] \
      || die "pkgver differs from nitid-setup-vfx's VFX_VERSION"
    grep -q "$(get SHA256 "$repo/packaging/linux/nitid-setup-vfx")" PKGBUILD || die "checksum differs from nitid-setup-vfx's"
    ;;
  nitid-dlss-runtime)
    [ "$(get pkgver PKGBUILD)" = "$(get DLSS_VERSION "$repo/packaging/linux/nitid-setup-dlss")" ] \
      || die "pkgver differs from nitid-setup-dlss's DLSS_VERSION"
    for sum in $(grep -oE '\b[0-9a-f]{64}\b' "$repo/packaging/linux/nitid-setup-dlss"); do
      grep -q "$sum" PKGBUILD || die "checksum $sum (nitid-setup-dlss) is missing"
    done
    ;;
  *) die "unknown package" ;;
esac

if [ "$name" = nitid ]; then
  imgui=$(sed -nE 's/^set\(NITID_IMGUI_VERSION ([0-9.]+)\)/\1/p' "$repo/apps/nitid/CMakeLists.txt")
  sed -i -E "s/^_vfx_commit=.*/_vfx_commit=$MAXINE_VFX_SDK_COMMIT/; s/^_dlss_commit=.*/_dlss_commit=$DLSS_SDK_COMMIT/;
             s/^_dlss_version=.*/_dlss_version=$DLSS_SDK_VERSION/; s/^_imgui_version=[0-9.]*/_imgui_version=$imgui/" PKGBUILD
fi
case "$name" in nitid|nitid-bin) updpkgsums ;; esac
if [ "$name" = nitid ]; then  # the DLSS loader compiled into libnitid-dlss.so: the copy every Nitid build uses
  f="dlss-${DLSS_SDK_COMMIT::12}-lib_Linux_x86_64_libnvsdk_ngx.a"
  [ -f "$f" ] || f="${SRCDEST:-.}/$f"
  echo "$DLSS_NGX_LIB_SHA256  $f" | sha256sum -c --quiet - || die "libnvsdk_ngx.a checksum"
fi
makepkg --printsrcinfo > .SRCINFO
echo "$name: $(get pkgver PKGBUILD)-$(get pkgrel PKGBUILD)"
