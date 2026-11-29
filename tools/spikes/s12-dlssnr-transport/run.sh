#!/usr/bin/env bash
# S12: moving frames between Nitid (CUDA memory) and the DLSS 5 helper under Proton: shared file vs shared GPU memory.
#
#   tools/spikes/s12-dlssnr-transport/run.sh [proton name]      (default: GE-Proton11-12)
#
# Builds the helper (libnitid/dlss5-helper/build.sh) and the client, then runs 1080p and 4K with each transport,
# 32 frames each. Needs nvngx_dlssnr.dll ($NITID_DLSSNR_DLL, default: the copy nitid-setup-dlss5 installed).
# Output: output-<date>.md here.
set -uo pipefail
root="$(cd "$(dirname "$0")/../../.." && pwd)"
here="$root/tools/spikes/s12-dlssnr-transport"
bin="$root/build-spikes/s12-dlssnr-transport"
dll="${NITID_DLSSNR_DLL:-${XDG_DATA_HOME:-$HOME/.local/share}/nitid/dlss5/nvngx_dlssnr.dll}"
steam="$HOME/.local/share/Steam"
name="${1:-GE-Proton11-12}"
proton="$steam/compatibilitytools.d/$name"
[ -x "$proton/proton" ] || proton="$steam/steamapps/common/$name"
[ -x "$proton/proton" ] || { echo "Proton not found: $name"; exit 1; }
tmp=/tmp/s12-dlssnr
day="$(date +%F)"
report="$here/output-$day.md"
n=32

mkdir -p "$bin" "$tmp"
"$root/libnitid/dlss5-helper/build.sh" "$bin/helper" > "$bin/helper-build.log" 2>&1 || { cat "$bin/helper-build.log"; exit 1; }
g++ -std=c++20 -O2 -Wall -I/opt/cuda/include -o "$bin/s12-client" "$here/client.cpp" -L/opt/cuda/lib64 -lcuda || exit 1

if [ ! -f "$tmp/in-1080.rgba" ]; then
  ffmpeg -v error -y -ss 14 -i "$root/results/media/sintel_trailer-1080p.mp4" -frames:v $n -f rawvideo -pix_fmt rgba "$tmp/in-1080.rgba"
  ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s 1920x1080 -i "$tmp/in-1080.rgba" -vf scale=3840:2160:flags=bicubic \
    -f rawvideo -pix_fmt rgba "$tmp/in-2160.rgba"
fi

{
  echo "# S12 output ($day)"
  echo
  echo "- Proton: $name ($(cut -d' ' -f2 "$proton/version"))"
  echo "- Driver: $(cat /sys/module/nvidia/version), kernel $(uname -r), ptrace_scope $(cat /proc/sys/kernel/yama/ptrace_scope)"
  echo "- DLL sha256 \`$(sha256sum "$dll" | cut -c1-16)…\`; input: Sintel trailer 0:14, $n frames"
  echo
} > "$report"

for size in "1920 1080" "3840 2160"; do
  set -- $size
  for t in host gpu; do
    echo "== ${1}x$2 $t"
    out="$tmp/out-$2-$t.rgba"
    "$bin/s12-client" "$proton" "$bin/helper" "$dll" "$tmp/in-$2.rgba" $1 $2 $n $t "$out" > "$tmp/log-$2-$t.txt" 2>&1
    code=$?
    {
      echo "## ${1}x$2, $t"
      echo
      echo '```'
      cat "$tmp/log-$2-$t.txt"
      [ -f "$out" ] && echo "output sha256: $(sha256sum "$out" | cut -c1-16)"
      echo "exit code $code"
      echo '```'
      echo
    } >> "$report"
    grep -E "transport:|ready|median|RESULT" "$tmp/log-$2-$t.txt"
    [ -f "$out" ] && echo "output sha256: $(sha256sum "$out" | cut -c1-16)"
  done
done
echo "report: $report"
