#!/usr/bin/env bash
# 0.12 step 3 (0.12.2): where Nitid finds NVIDIA's runtimes, and what it says when it can't.
# Runs the release tarball (built from HEAD) in five situations and checks `nitid-cli info`:
#  1. Started like the app menu does (systemd's user manager: no ~/.bashrc), with the AUR runtimes in /usr/lib/nitid.
#     Also a 2 s export with DLSS + DLSS frame generation, so the runtime found is really used.
#  2. A per-user copy (what nitid-setup-vfx / -dlss install) next to the AUR's: the per-user copy wins.
#  3. NITID_VFX_DIR / NITID_DLSS_DIR set (as in a ~/.bashrc): "set by ...".
#  4. Those variables pointing at an empty folder: "only there" for both (0.12.2: VFX too).
#  5. A fresh PC: /usr/lib/nitid hidden (bubblewrap, no root) and an empty XDG_DATA_HOME: the messages name the AUR
#     package and the setup script and list the folders searched; DLSS 5 says how to add the DLL.
# Nothing is installed and no password is asked; everything goes to a temporary folder.
#
#   tests/v0.12/03-runtime-messages/run.sh [tarball]   (default: results/aur-test/tarball, from tests/v0.12/02)
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
version=$(sed -nE 's/^project\(nitid_superbuild VERSION ([0-9.]+).*/\1/p' "$repo/CMakeLists.txt")
tarball=${1:-$repo/results/aur-test/tarball/nitid-$version-linux-x86_64.tar.gz}
media="$repo/results/media/lq_540p.mp4"
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -qv kwin; then
  echo "a GPU program is running (a game?): not running"; exit 1
fi
for d in /usr/lib/nitid/vfx/nvvfx/libs /usr/lib/nitid/dlss; do
  [ -d "$d" ] || { echo "needs the AUR runtimes installed ($d missing)"; exit 1; }
done

tmp=$(mktemp -d /tmp/nitid-runtime-test.XXXXXX)
trap 'rm -rf "$tmp"' EXIT
tar -xzf "$tarball" -C "$tmp"
cli=$(ls -d "$tmp"/nitid-*-linux-x86_64)/bin/nitid-cli
mkdir -p "$tmp/empty" "$tmp/fresh" "$tmp/user/nitid"
ln -s /usr/lib/nitid/vfx "$tmp/user/nitid/vfx"    # stands in for nitid-setup-vfx's copy
ln -s /usr/lib/nitid/dlss "$tmp/user/nitid/dlss"  # and nitid-setup-dlss's
unset NITID_VFX_DIR NITID_DLSS_DIR NITID_DLSS_MODULE NITID_DLSS5_DLL NITID_DLSS5_HELPER_DIR NITID_PROTON

echo "## Nitid $("$cli" --version), commit $(git -C "$repo" rev-parse --short HEAD), $(date -I)"
echo "Tarball: $(basename "$tarball") (sha256 $(sha256sum "$tarball" | cut -c1-16)...)"
fail=0
show() {  # show <title> <info output file>
  echo; echo "### $1"; echo '```'
  sed -n '/^VFX runtime/,/^Protons/p' "$2" | grep -v '^Protons\|^Optical' | sed -e "s|$tmp|<tmp>|g"
  echo '```'
}
expect() {  # expect <file> <fixed text> <what>
  if grep -qF -- "$2" "$1"; then echo "- ✅ $3"; else echo "- ❌ $3 (no \"$2\")"; fail=1; fi
}

# 1. Like the app menu
systemd-run --user --wait --pipe --quiet bash -c "env | grep -c '^NITID_' || true; '$cli' info 2>/dev/null" > "$tmp/1.txt"
systemd-run --user --wait --pipe --quiet bash -c "'$cli' export '$media' -o '$tmp/out.mkv' --size 1920x1080 --duration 2 -q \
  --upscale dlss --frame-gen dlss --multiplier 2 > '$tmp/1-export.txt' 2>&1 && echo ok || echo failed" > "$tmp/1-rc.txt"
show "1. Started like the app menu (systemd user manager, no ~/.bashrc)" "$tmp/1.txt"
[ "$(head -1 "$tmp/1.txt")" = 0 ] && echo "- ✅ no NITID_* variables" || { echo "- ❌ NITID_* variables set"; fail=1; }
expect "$tmp/1.txt" "from          /usr/lib/nitid/vfx/nvvfx/libs (installed for all users)" "VFX from the AUR package"
expect "$tmp/1.txt" "from          /usr/lib/nitid/dlss (installed for all users)" "DLSS from the AUR package"
if [ "$(cat "$tmp/1-rc.txt")" = ok ]; then
  echo "- ✅ export with DLSS + DLSS frame generation: $(ffprobe -v error -select_streams v:0 -count_frames \
    -show_entries stream=width,height,nb_read_frames -of csv=p=0 "$tmp/out.mkv") (width, height, frames)"
else
  echo "- ❌ export failed:"; tail -5 "$tmp/1-export.txt"; fail=1
fi

# 2. A per-user copy too
XDG_DATA_HOME="$tmp/user" "$cli" info > "$tmp/2.txt" 2>/dev/null
show "2. A per-user copy (nitid-setup-vfx / -dlss) and the AUR's" "$tmp/2.txt"
expect "$tmp/2.txt" "nitid/vfx/nvvfx/libs (your user's copy, from nitid-setup-vfx)" "VFX: the per-user copy wins"
expect "$tmp/2.txt" "nitid/dlss (your user's copy, from nitid-setup-dlss)" "DLSS: the per-user copy wins"

# 3. Variables (like the developer's ~/.bashrc)
NITID_VFX_DIR=/usr/lib/nitid/vfx/nvvfx/libs NITID_DLSS_DIR=/usr/lib/nitid/dlss "$cli" info > "$tmp/3.txt" 2>/dev/null
show "3. NITID_VFX_DIR / NITID_DLSS_DIR set" "$tmp/3.txt"
expect "$tmp/3.txt" "(set by NITID_VFX_DIR)" "VFX: set by NITID_VFX_DIR"
expect "$tmp/3.txt" "(set by NITID_DLSS_DIR)" "DLSS: set by NITID_DLSS_DIR"

# 4. Variables pointing at an empty folder
NITID_VFX_DIR="$tmp/empty" NITID_DLSS_DIR="$tmp/empty" "$cli" info > "$tmp/4.txt" 2>/dev/null
show "4. The variables point at an empty folder" "$tmp/4.txt"
expect "$tmp/4.txt" "set by NITID_VFX_DIR; unset it to search the usual places" "VFX: only that folder"
expect "$tmp/4.txt" "set by NITID_DLSS_DIR; unset it to search the usual places" "DLSS: only that folder"

# 5. A fresh PC
XDG_DATA_HOME="$tmp/fresh" bwrap --dev-bind / / --tmpfs /usr/lib/nitid "$cli" info > "$tmp/5.txt" 2>/dev/null
show "5. A fresh PC (/usr/lib/nitid hidden, nothing in XDG_DATA_HOME)" "$tmp/5.txt"
expect "$tmp/5.txt" "install nitid-vfx-runtime (Arch Linux: AUR) or run nitid-setup-vfx" "VFX: how to install it"
expect "$tmp/5.txt" "install nitid-dlss-runtime (Arch Linux: AUR) or run nitid-setup-dlss" "DLSS: how to install it"
sed -i "s|$tmp|<tmp>|g" "$tmp/5.txt"
expect "$tmp/5.txt" "Searched: <tmp>/fresh/nitid/vfx/nvvfx/libs" "VFX: lists the folders searched, the per-user one first"
expect "$tmp/5.txt" "Searched: <tmp>/fresh/nitid/dlss" "DLSS: lists the folders searched, the per-user one first"
expect "$tmp/5.txt" "/usr/lib/nitid/vfx/nvvfx/libs" "VFX: /usr/lib/nitid among them"
expect "$tmp/5.txt" "/usr/lib/nitid/dlss" "DLSS: /usr/lib/nitid among them"
expect "$tmp/5.txt" "run nitid-setup-dlss5 /path/to/nvngx_dlssnr.dll with your own copy" "DLSS 5: how to add the DLL"

echo
[ "$fail" = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
