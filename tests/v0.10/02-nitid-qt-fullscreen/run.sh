#!/usr/bin/env bash
# 0.10 step 2: nitid-qt froze after a fullscreen switch (a GPU fault: Qt sampled the destroyed video image).
#
#   tests/v0.10/02-nitid-qt-fullscreen/run.sh [nitid-qt binary] [runs]
#
# Fullscreen and back (F11 twice, panels, Tab), repeated:
#  A. Upscaling and frame generation off: the worst case. The pipeline doesn't change size, so the new video image
#     usually got the old one's handle back (that was what kept Qt on the destroyed image).
#  B. Default settings (VSR + frame generation): rarer, the pipeline rebuild changes the allocations in between.
#  C. As A with Vulkan validation: Nitid's messages. (Validation hides the freeze: the layer gives every object a
#     handle of its own, so a new image never has the old one's.)
# Each run: exit code (124 = froze, killed by the timeout), keys acted, GPU faults (NVIDIA Xid in the kernel log, if
# readable), Qt's "device lost", Nitid's validation messages (C). Opens windows: don't type while it runs.
set -uo pipefail
root=$(cd "$(dirname "$0")/../../.." && pwd)
qt=$(realpath "${1:-$root/build/apps/nitid-qt/nitid-qt}")
runs=${2:-10}
video="$root/results/media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v010-02
rm -rf "$out"; mkdir -p "$out/config"
export XDG_CONFIG_HOME="$out/config"
cd /tmp  # not the build tree (its NitidQt folder would hide a missing embedded QML module)

qtver=$(ldd "$qt" | grep -oP 'libQt6Core\.so\.6 => \K\S+' | xargs -r readlink -f | grep -oP '\d+\.\d+\.\d+$')
echo "nitid-qt: $qt ($("$qt" --version)), Qt $qtver"
echo
xid_readable=1
journalctl -k -n 1 --no-pager >/dev/null 2>&1 || xid_readable=0

run_case() {  # title, tag, extra options...
  local title=$1 tag=$2; shift 2
  local froze=0 xids=0 lost=0 vk=0
  echo "### $title ($runs runs)"
  echo
  echo "| Run | Exit code | Keys acted | GPU faults (Xid lines) | Device lost | Nitid validation messages |"
  echo "|---|---|---|---|---|---|"
  for i in $(seq "$runs"); do
    local log="$out/$tag-$i.log" since
    since=$(date '+%F %T')
    timeout 30 "$qt" "$video" --width 1280 --height 720 --no-audio --start 14 --ui on --quit-after 9 \
      --test-key 1:P 2:F11 4:I 5:F11 6:Tab 7:Tab "$@" >"$log" 2>&1
    local rc=$? x="-" d v
    sleep 1
    [ $xid_readable = 1 ] && x=$(journalctl -k --since "$since" --no-pager | grep -c 'Xid.*nitid-qt')
    d=$(grep -c 'Device loss' "$log"); v=$(grep -oE 'VUID-[A-Za-z0-9_-]+' "$log" | grep -vc 'initialLayout-12478')
    echo "| $i | $rc | $(grep -c 'test key' "$log") of 6 | $x | $d | $v |"
    [ $rc = 124 ] && froze=$((froze + 1)); [ "$x" != "-" ] && [ "$x" -gt 0 ] && xids=$((xids + 1))
    [ "$d" -gt 0 ] && lost=$((lost + 1)); vk=$((vk + v))
  done
  echo
  echo "**$froze of $runs froze; GPU faults in $xids, device lost in $lost; $vk Nitid validation messages.**"
  echo
}

run_case "A. Upscaling and frame generation off" worst --frame-gen off --upscale off
run_case "B. Default settings (VSR + frame generation)" defaults
run_case "C. As A, with Vulkan validation" validation --frame-gen off --upscale off --validation
