#!/usr/bin/env bash
# 0.12 step 2: the AUR packages (packaging/arch/aur).
#  1. Builds them in Docker from the current commit: a source archive of HEAD for `nitid`, and a release tarball built
#     from HEAD for `nitid-bin` (into results/aur-test, never out/). namcap checks them.
#  2. Installs them into a clean Arch Linux container with their dependencies and checks them (test.sh).
#  3. Runs the packaged files on this machine's GPU, unpacked into a temporary folder: nothing is installed and no
#     password is needed. NVIDIA's runtimes come from the runtime packages (the user's own copies are hidden).
#
#   tests/v0.12/02-aur-packages/run.sh [tarball]    (a tarball built from HEAD; default: build one)
#   tests/v0.12/02-aur-packages/run.sh --gpu-only   (only step 3, with the packages of the last run)
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../../.." && pwd)
version=$(sed -nE 's/^project\(nitid_superbuild VERSION ([0-9.]+).*/\1/p' "$repo/CMakeLists.txt")
res="$repo/results/aur-test"
media="$repo/results/media/lq_540p.mp4"
mkdir -p "$res"

echo "## Nitid $version, commit $(git -C "$repo" rev-parse --short HEAD), $(date -I)"
[ -z "$(git -C "$repo" status --porcelain -- libnitid apps CMakeLists.txt packaging/desktop packaging/linux)" ] \
  || echo "(note: uncommitted changes in the sources; the source archive is HEAD)"

# --- 1 + 2: build, namcap, clean install -------------------------------------------------------------------------
gpu_only=0
[ "${1:-}" = --gpu-only ] && { gpu_only=1; shift; }
if [ "$gpu_only" = 0 ]; then
git -C "$repo" archive --prefix="Nitid-$version/" -o "$res/nitid-$version-source.tar.gz" HEAD
tarball=${1:-}
if [ -z "$tarball" ]; then
  echo ">> building a release tarball from HEAD (packaging/linux/docker-build.sh, into results/aur-test/tarball)"
  "$repo/packaging/linux/docker-build.sh" "$res/tarball" > "$res/tarball-build.log" 2>&1 \
    || { tail -20 "$res/tarball-build.log"; exit 1; }
  tarball="$res/tarball/nitid-$version-linux-x86_64.tar.gz"
fi
"$repo/packaging/arch/aur/test.sh" "$res/pkgs" --source "$res/nitid-$version-source.tar.gz" --tarball "$tarball"

echo ">> package contents"
for f in "$res"/pkgs/*/*.pkg.tar.zst; do
  case "$f" in *-debug-*) continue ;; esac
  printf '   %-58s %6s  %4d files\n' "$(basename "$f")" "$(du -h "$f" | cut -f1)" "$(bsdtar -tf "$f" | grep -vc '/$\|^\.')"
done
echo ">> namcap (errors and warnings)"
grep -hE ' (E|W): ' "$res"/pkgs/*/namcap.txt | cut -c1-200 | sed 's/^/   /' || echo "   none"
fi

# --- 3: the packaged files on this GPU -------------------------------------------------------------------------
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then
  echo "a GPU program is running (a game?): skipping the GPU part"; exit 1
fi
root=$(mktemp -d /tmp/nitid-aur-run.XXXXXX)
trap 'rm -rf "$root"' EXIT
pick() { ls "$res/pkgs/$1"/$2-[0-9]*.pkg.tar.zst | grep -v -- '-debug-' | head -1; }
mkdir -p "$root/src" "$root/bin" "$root/home"
for p in "nitid libnitid" "nitid nitid" "nitid nitid-qt" "nitid nitid-cli" "nitid-vfx-runtime nitid-vfx-runtime" \
         "nitid-dlss-runtime nitid-dlss-runtime"; do
  bsdtar -xf "$(pick $p)" -C "$root/src"
done
bsdtar -xf "$(pick nitid-bin nitid-bin)" -C "$root/bin"
# Hide the user's own runtimes (~/.local/share/nitid): only the packaged ones may be found
export XDG_DATA_HOME="$root/home" XDG_CONFIG_HOME="$root/home/config" XDG_CACHE_HOME="$root/home/cache" XDG_STATE_HOME="$root/home/state"

gpu_run() {  # gpu_run <label> <bin dir> [env ...]
  local label=$1 bin=$2
  shift 2
  echo ">> $label"
  env "$@" "$bin/nitid-cli" info > "$root/info.txt" 2>&1 || true
  grep -E 'VFX runtime .* loaded from|DLSS [0-9.]+ from|^AI upscaling|^Frame gen|^DLSS ' "$root/info.txt" \
    | sed -e "s|$root|<tmp>|g" -e 's/^/   /'
  local out="$root/out.mkv" fails=0
  for args in "--upscale ultra --frame-gen high --multiplier 2" "--upscale dlss --frame-gen dlss --multiplier 2"; do
    rm -f "$out"
    if env "$@" "$bin/nitid-cli" export "$media" -o "$out" --size 1920x1080 --duration 3 -q $args > "$root/export.txt" 2>&1; then
      echo "   export $args: $(ffprobe -v error -select_streams v:0 -count_frames -show_entries stream=width,height,nb_read_frames,r_frame_rate -of csv=p=0 "$out")"
    else
      echo "   export $args: FAILED"; sed 's/^/     /' "$root/export.txt" | tail -5; fails=1
    fi
  done
  local app
  for app in nitid nitid-qt; do  # the players start, play and quit (window for 5 s)
    timeout -s INT 5 env "$@" "$bin/$app" --volume 0 --upscale ultra "$media" > "$root/$app.txt" 2>&1 && rc=0 || rc=$?
    if [ "$rc" = 124 ] || [ "$rc" = 0 ]; then echo "   $app: played 5 s"; else echo "   $app: exit $rc"; tail -5 "$root/$app.txt"; fails=1; fi
  done
  return $fails
}
fail=0
gpu_run "source packages (libnitid + nitid + nitid-qt + nitid-cli), runtimes from the runtime packages" "$root/src/usr/bin" || fail=1
gpu_run "nitid-bin (/opt/nitid), runtimes from the runtime packages" "$root/bin/opt/nitid/bin" \
  NITID_VFX_DIR="$root/src/usr/lib/nitid/vfx/nvvfx/libs" NITID_DLSS_DIR="$root/src/usr/lib/nitid/dlss" || fail=1
[ "$fail" = 0 ] && echo ">> all passed" || { echo ">> FAILED"; exit 1; }
