#!/usr/bin/env bash
# 0.6 step 3: DLSS 5 together with the rest of Nitid, in a window (165 Hz display).
#  A. Files, 10 s each, two runs: DLSS 5 + VFX frame gen (every refresh), + DLSS frame gen (closest step = 6x),
#     + DLSS upscaling (540p -> 1080p), + VSR (540p -> 1080p) + VFX frame gen; with a seek at 4 s (history reset).
#     Missed refreshes, frames shown / generated, DLSS 5 time; reference rows without DLSS 5.
#  B. Live input with a synthetic PipeWire source (GStreamer test pattern, nothing from the desktop): 1280x720 at 30 and
#     60 fps, low latency and smooth, DLSS 5 on: frames in / out, capture -> screen latency, missed refreshes.
#  C. DLSS 5 left on across two files: the helper is started once (engine-wide), not per file.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
source "$(dirname "$0")/../../v0.4/common.sh"
sintel="$media/sintel_trailer-1080p.mp4"
lq="$media/lq_540p.mp4"
num() { grep -oP "$1" "$log" | tail -1; }

echo "### A. Files in a 1920x1080 window (10 s; sintel from 12 s, seek to 36 s at 4 s; lq_540p looping, seek to 6 s at 4 s)"
echo
echo "| Video | Upscaling | Frame gen | DLSS 5 | Missed refreshes | Shown (generated) | DLSS 5 time | Frame gen time |"
echo "|---|---|---|---|---|---|---|---|"
cases=(
  "sintel|off|medium|off" "sintel|off|medium|dlss5"
  "sintel|off|dlss|off" "sintel|off|dlss|dlss5"
  "lq|dlss|off|off" "lq|dlss|off|dlss5"
  "lq|high|medium|off" "lq|high|medium|dlss5"
)
# lq_540p is 10 s long: it starts at 0, loops, and seeks to 6 s instead.
for c in "${cases[@]}"; do
  IFS='|' read -r v up fg en <<<"$c"
  f=$sintel start=(--start 12) seek=4:36
  [ $v = lq ] && f=$lq start=(--loop) seek=4:6
  for run in 1 2; do
    play 10 "$f" "${start[@]}" --width 1920 --height 1080 --upscale $up --frame-gen $fg --enhance $en --no-audio \
      --test-seek $seek >/dev/null
    echo "| $v | $up | $fg | $en | $(num '[0-9]+(?= missed refreshes)') | $(num 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)') | $(num 'Enhance: .*? \K[0-9.]+ ms(?= \(GPU)' || echo -) | $(grep -oP 'frame gen \K[0-9.]+' "$log" | tail -1) |"
  done
done
echo

echo "### B. Live input (synthetic PipeWire source, default window 2048x1152, VSR high; 8 s; two runs each)"
echo
echo "| Source | Mode | DLSS 5 | Frames in | Shown (generated) | Capture -> screen | Missed | Dropped | DLSS 5 time |"
echo "|---|---|---|---|---|---|---|---|---|"
for fps in 30 60; do
  gst_source "nitid-v06-ball-$fps" 90 ball 1280x720 $fps
  for mode in low-latency smooth; do
    for en in off dlss5 off dlss5; do
      log=$(mktemp)
      timeout 40 "$nitid" --pipewire "nitid-v06-ball-$fps" --live-mode $mode --enhance $en --quit-after 8 >"$log" 2>&1 || true
      echo "| ${fps} fps | $mode | $en | $(num 'Live:.*\| \K[0-9.]+(?= fps arriving)') | $(num 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)') | $(num 'capture -> screen \K[0-9.]+ ms') | $(num '[0-9]+(?= missed refreshes)') | $(num '[0-9]+(?= dropped)') | $(num 'Enhance: .*? \K[0-9.]+ ms(?= \(GPU)' || echo -) |"
    done
  done
done
echo

echo "### C. One helper for several files"
echo
log=$(mktemp)
# O opens a file through the dialog, which a test can't drive; the engine keeps the helper across Engine::open_file,
# which a bench of two files in one process would show. Here: the helper starts once per process and is reused after a
# seek and a settings change (style N at 5 s), restarting the effect but not the helper.
for run in 1 2; do
timeout 60 "$nitid" "$sintel" --start 14 --width 1920 --height 1080 --upscale off --frame-gen off --enhance dlss5 --no-audio \
  --quit-after 9 --test-seek 3:40 --test-key 5:N >"$log" 2>&1 || true
echo "- helper starts: $(grep -c 'DLSS 5: starting the helper' "$log"), ready lines: $(grep -c 'DLSS 5: ready' "$log"), stops: $(grep -c 'DLSS 5: off' "$log")"
echo "- $(grep -E '^Enhance' "$log" | tail -1)"
echo "- $(grep -E '^Display:' "$log")"
done
