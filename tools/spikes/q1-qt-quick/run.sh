#!/usr/bin/env bash
# Spike Q1: Qt Quick as Nitid's interface: Qt on the engine's Vulkan device, the engine's texture output shown by a
# Qt Quick item, a QML control bar on top, the shared player logic (apps/core) driving it.
#  A. Picture: the spike's picture (texture output, --capture-at) against nitid's window image, same settings.
#  B. Nitid's window with the QML bar (Qt's grabWindow of Nitid's own window).
#  C. Pacing at the display refresh: nitid vs the spike with Qt's threaded and basic render loops, frame generation
#     at the refresh and off, two runs each.
#  D. Resizing while playing (the image is replaced while Qt uses it), with Vulkan validation.
#  E. Live input (a synthetic PipeWire test pattern): frames in / out and the capture -> screen delay.
# Builds the spike against libnitid installed from ./build into /tmp/nitid-prefix.
set -uo pipefail
here="$(cd "$(dirname "$0")" && pwd)"
root="$(cd "$here/../../.." && pwd)"
source "$root/tests/v0.4/common.sh"
nitid="$root/build/apps/nitid/nitid"
q1="$root/build-q1/q1-qt-quick"
sintel="$root/results/media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-q1
rm -rf "$out"; mkdir -p "$out"

cmake --install "$root/build" --prefix /tmp/nitid-prefix >/dev/null
cmake -S "$here" -B "$root/build-q1" -G Ninja -DCMAKE_PREFIX_PATH=/tmp/nitid-prefix >/dev/null && cmake --build "$root/build-q1" >/dev/null || { echo "build failed"; exit 1; }
echo "Qt $(pacman -Q qt6-declarative 2>/dev/null | cut -d' ' -f2), $(nvidia-smi --query-gpu=name,driver_version --format=csv,noheader)"
echo

echo "### A. Picture (sintel 1080p at 14.5 s, 1280x720, frame generation off, no on-screen controls)"
echo
echo "| Case | nitid vs spike |"
echo "|---|---|"
pic() {  # pic <name> <args...>
  local n=$1; shift
  local f=${n%% *}
  timeout 90 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --start 14 --capture-at 14.5 --capture-prefix "$out/$f.nitid" "$@" >/dev/null 2>&1
  timeout 90 "$q1" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --start 14 --capture-at 14.5 --capture-prefix "$out/$f.q1" "$@" >"$out/$f.q1.log" 2>&1
  local a="$out/$f.nitid_14.50s.ppm" b="$out/$f.q1_14.50s.ppm"
  if [ -f "$a" ] && [ -f "$b" ]; then
    cmp -s "$a" "$b" && echo "| $n | identical (bit for bit) |" || echo "| $n | different, PSNR $(psnr "$a" "$b") dB |"
  else
    echo "| $n | **missing image** |"
  fi
}
pic "video (letterboxed)"
pic "compare view (FSR, split 0.3)" --compare --compare-split 0.3 --upscale fsr
echo

echo "### B. Nitid's window with the QML control bar"
echo
Q1_GRAB="$out/window.png:1.5" timeout 60 "$q1" "$sintel" --width 1280 --height 720 --no-audio --start 14 --quit-after 5 >/dev/null 2>&1
ffmpeg -hide_banner -loglevel error -y -i "$out/window.png" -q:v 3 "$here/window-qt-quick.jpg" && echo "window-qt-quick.jpg: the spike's window at 1.5 s (Qt's grabWindow: Nitid's window only)."
echo

echo "### C. Pacing (sintel 1080p from 12 s, 1280x720 window, 12 s)"
echo
echo "nitid counts missed refreshes with present-wait (when frames reach the screen); the spike can't see Qt's swapchain"
echo "and counts gaps of more than 1.5 refreshes between its frames on the render thread (Qt blocks there on FIFO)."
echo
echo "| App | Frame generation | Run | Display fps | Missed refreshes | Output frames (generated) | Real frames shown, skipped |"
echo "|---|---|---|---|---|---|---|"
pace() {  # pace <label> <fg label> <run> <cmd...>
  local label=$1 fg=$2 r=$3; shift 3
  local log="$out/pace.log"
  "$@" >"$log" 2>&1
  echo "| $label | $fg | $r | $(grep -oP 'Display:\s+\K[0-9.]+(?= fps)' "$log") | $(grep -oP '[0-9]+(?= missed refreshes)' "$log") | $(grep -oP 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)' "$log") | $(grep -oP '[0-9]+ real frames shown, [0-9]+ skipped' "$log") |"
}
for r in 1 2; do
  for fg in "medium per refresh:--frame-gen medium" "off:--frame-gen off"; do
    flabel=${fg%%:*}; fargs=${fg#*:}
    common=("$sintel" --width 1280 --height 720 --no-audio --start 12 --quit-after 12 $fargs)
    pace "nitid (SDL, own swapchain)" "$flabel" $r timeout 60 "$nitid" "${common[@]}"
    pace "spike, Qt threaded loop" "$flabel" $r env QSG_RENDER_LOOP=threaded timeout 60 "$q1" "${common[@]}"
    pace "spike, Qt basic loop" "$flabel" $r env QSG_RENDER_LOOP=basic timeout 60 "$q1" "${common[@]}"
  done
done
echo

echo "### D. Resizing while playing (1280x720 -> 1600x900 at 3 s -> 960x540 at 5 s -> 1280x720 at 7 s, validation on)"
echo
Q1_RESIZE="3:1600x900,5:960x540,7:1280x720" timeout 60 "$q1" "$sintel" --width 1280 --height 720 --no-audio --start 14 --quit-after 9 --validation >"$out/resize.log" 2>&1
rc=$?
echo "| Exit code | Resizes | Output frames | Validation messages: Nitid's / Qt 6.12.0's PREINITIALIZED images | Missed refreshes |"
echo "|---|---|---|---|---|"
nv=$(grep -oE 'VUID-[A-Za-z0-9_-]+' "$out/resize.log" | grep -vc 'VUID-VkImageCreateInfo-initialLayout-12478'); qv=$(grep -c 'VUID-VkImageCreateInfo-initialLayout-12478' "$out/resize.log")
echo "| $rc | $(grep -c 'window resized' "$out/resize.log") | $(grep -oP 'Played:.*?, \K[0-9]+ output frames' "$out/resize.log") | $nv / $qv | $(grep -oP '[0-9]+(?= missed refreshes)' "$out/resize.log") |"
echo

echo "### E. Live input (PipeWire test pattern 1280x720 at 60 fps, smooth mode, 10 s)"
echo
echo "nitid's delay includes the measured time to the screen (present-wait); the spike's includes an estimate (3 refreshes)."
echo
echo "| App | Frames in | Output frames (generated) | Capture -> screen | Display fps | Missed refreshes |"
echo "|---|---|---|---|---|---|"
for app in nitid q1; do
  bin=$nitid; label="nitid"; [ $app = q1 ] && bin=$q1 && label="spike (threaded)"
  gst_source nitid-q1-src 20 ball 1280x720 60
  timeout 40 "$bin" --pipewire nitid-q1-src --width 1280 --height 720 --quit-after 10 >"$out/live-$app.log" 2>&1
  log="$out/live-$app.log"
  echo "| $label | $(grep -oP 'Live:.*\| \K[0-9.]+(?= fps arriving)' "$log") fps | $(grep -oP 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)' "$log") | $(grep -oP 'capture -> screen \K[0-9.]+ ms' "$log") | $(grep -oP 'Display:\s+\K[0-9.]+(?= fps)' "$log") | $(grep -oP '[0-9]+(?= missed refreshes)' "$log") |"
  sleep 9
done
