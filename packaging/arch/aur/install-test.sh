#!/usr/bin/env bash
# Installs the built AUR packages into a clean Arch Linux (archlinux:latest, as root) the way a user would, with
# their dependencies from Arch's repositories, and checks them: versions, no missing libraries, menu entries, the
# NVIDIA runtimes where Nitid looks, then removal. First the source build (libnitid, nitid, nitid-qt, nitid-cli),
# then nitid-bin in their place. No GPU: the programs only start (--version / --help), they don't play.
#
#   install-test.sh <nitid version> <packages dir: build-packages.sh's out dir>
set -euo pipefail

version=${1:?version}
pkgs=${2:?packages dir}
fail=0
bad() { echo "FAIL: $*"; fail=1; }
pick() { ls "$pkgs/$1"/$2-[0-9]*.pkg.tar.zst | grep -v -- '-debug-' | head -1; }  # pick <dir> <name>

pacman -Syu --noconfirm --needed desktop-file-utils >/dev/null

check_common() {  # check_common <label>
  local b v
  for b in nitid nitid-qt nitid-cli; do
    v=$("$b" --version 2>&1) || bad "$1: $b --version failed: $v"
    [ "$v" = "$version" ] || bad "$1: $b --version says '$v'"
  done
  for b in nitid-setup-vfx nitid-setup-dlss nitid-setup-dlss5; do "$b" --help >/dev/null || bad "$1: $b --help"; done
  nitid --help >/dev/null || bad "$1: nitid --help"
  nitid-qt --help >/dev/null || bad "$1: nitid-qt --help"
  nitid-cli --help >/dev/null || bad "$1: nitid-cli --help"
  local missing
  # NVIDIA's VFX libraries find each other only because Nitid loads them in order from their folder (vfx_api.cpp):
  # look there too, as Nitid does
  missing=$(for f in $(readlink -f /usr/bin/nitid /usr/bin/nitid-qt /usr/bin/nitid-cli) "$(dirname "$(readlink -f /usr/bin/nitid)")"/../lib/libnitid*.so* \
              /usr/lib/nitid/vfx/nvvfx/libs/libVideoFX.so /usr/lib/nitid/dlss/libnvidia-ngx-dlss.so.*; do
              LD_LIBRARY_PATH=/usr/lib/nitid/vfx/nvvfx/libs ldd "$f" 2>/dev/null | sed "s|^|$f: |"; done | grep 'not found' || true)
  [ -z "$missing" ] || bad "$1: missing libraries: $missing"
  desktop-file-validate /usr/share/applications/nitid.desktop /usr/share/applications/nitid-qt.desktop || bad "$1: desktop files"
  grep -q '^Exec=nitid %f' /usr/share/applications/nitid.desktop || bad "$1: nitid.desktop Exec"
  [ -f "/usr/share/licenses/$2/LICENSE" ] || bad "$1: /usr/share/licenses/$2/LICENSE"
  echo "   $1: nitid $(nitid --version), nitid-qt $(nitid-qt --version), nitid-cli $(nitid-cli --version);" \
       "$(ls /usr/share/icons/hicolor/*/apps/nitid* 2>/dev/null | wc -l) icon files"
}

echo ">> runtimes"
pacman -U --noconfirm "$(pick nitid-vfx-runtime nitid-vfx-runtime)" "$(pick nitid-dlss-runtime nitid-dlss-runtime)" >/dev/null
[ -f /usr/lib/nitid/vfx/nvvfx/libs/libVideoFX.so ] || bad "VFX runtime not in /usr/lib/nitid/vfx"
ls /usr/lib/nitid/dlss/libnvidia-ngx-dlss.so.* >/dev/null || bad "DLSS runtime not in /usr/lib/nitid/dlss"
echo "   VFX $(cat /usr/lib/nitid/vfx/VERSION) ($(du -sh /usr/lib/nitid/vfx | cut -f1)), DLSS $(cat /usr/lib/nitid/dlss/VERSION) ($(du -sh /usr/lib/nitid/dlss | cut -f1))"

echo ">> source build: libnitid nitid nitid-qt nitid-cli"
pacman -U --noconfirm "$(pick nitid libnitid)" "$(pick nitid nitid)" "$(pick nitid nitid-qt)" "$(pick nitid nitid-cli)" >/dev/null
check_common "source build" nitid
[ -f /usr/lib/cmake/libnitid/libnitidConfig.cmake ] || bad "libnitid's CMake package"
[ -f /usr/share/licenses/libnitid/DLSS-SDK/LICENSE.txt ] || bad "libnitid: DLSS SDK license"
[ -f /usr/share/licenses/nitid/imgui/LICENSE.txt ] || bad "nitid: imgui license"
# only nitid-qt pulls in Qt
pacman -Qi nitid-cli | grep -q 'Depends On.*qt6' && bad "nitid-cli depends on Qt"
# NVIDIA's runtimes come with Nitid (0.12.2+: DLSS too)
for r in nitid-vfx-runtime nitid-dlss-runtime; do
  pacman -Qi libnitid | grep -q "Depends On.*$r" || bad "libnitid doesn't depend on $r"
done
pacman -Rns --noconfirm nitid nitid-qt nitid-cli libnitid >/dev/null
[ -e /usr/lib/libnitid.so.0 ] || [ -e /usr/bin/nitid ] && bad "files left after removal"

echo ">> nitid-bin"
pacman -U --noconfirm "$(pick nitid-bin nitid-bin)" >/dev/null
check_common "nitid-bin" nitid-bin
[ "$(readlink /usr/bin/nitid)" = /opt/nitid/bin/nitid ] || bad "nitid-bin: /usr/bin/nitid link"
for r in nitid-vfx-runtime nitid-dlss-runtime; do
  pacman -Qi nitid-bin | grep -q "Depends On.*$r" || bad "nitid-bin doesn't depend on $r"
done
pacman -Rns --noconfirm nitid-bin >/dev/null
[ -e /opt/nitid ] && bad "/opt/nitid left after removal"

[ "$fail" = 0 ] && echo ">> install test passed" || { echo ">> install test FAILED"; exit 1; }
