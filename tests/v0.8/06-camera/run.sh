#!/usr/bin/env bash
# 0.8 step 6: virtual camera (v4l2loopback). Needs the module loaded once (root):
#   sudo modprobe v4l2loopback devices=1 video_nr=42 card_label="Nitid Camera" exclusive_caps=1
# An "app" reading the camera is FFmpeg (-f v4l2). Nothing from the desktop is used: files and a synthetic PipeWire
# test pattern only.
#  A. nitid-cli camera (sintel, real time): what the app sees (format, rate) and whether the picture is the video's.
#  B. A square camera (1080x1080): the 16:9 picture fits with black bars.
#  C. The player sends what it shows (file), also while paused; cost in missed refreshes.
#  D. The player with live input (synthetic test pattern on PipeWire) into the camera.
#  E. Errors: not a loopback device; no device.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
source "$(dirname "$0")/../../v0.4/common.sh" 2>/dev/null || true
here="$(cd "$(dirname "$0")" && pwd)"
out=/tmp/nitid-v08-06
rm -rf "$out"; mkdir -p "$out"
dev=/dev/video42
sintel="$media/sintel_trailer-1080p.mp4"
[ -e $dev ] || { echo "no $dev: load v4l2loopback (see the top of this script)"; exit 1; }
grab() {  # grab <seconds> <out.mkv>: read the camera like an app would
  ffmpeg -v error -y -f v4l2 -i $dev -t "$1" -c:v ffv1 "$2" 2>&1 | tail -2
}
info() { ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=width,height,pix_fmt,nb_read_packets -of csv=p=0 "$1"; }
rate() { ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$1" | sort -g | awk 'NR==1{a=$1} {b=$1; n++} END{if(b>a) printf "%.1f", (n-1)/(b-a)}'; }

echo "### A. nitid-cli camera, sintel 1080p in real time (no upscaling, 24 fps)"
echo
"$nitid_cli" camera "$sintel" --device $dev --upscale off --seconds 9 > "$out/a.log" 2>&1 &
sleep 3
grab 4 "$out/a.mkv"
wait
echo '```'
grep -E '^(Camera|Input|Sent)' "$out/a.log"
echo '```'
echo "- the app read: $(info "$out/a.mkv") at $(rate "$out/a.mkv") fps"
# Frame 30 of the capture: which sintel frame is it (the run started at 0 s; the capture from ~3 s), and how close?
echo "- picture: capture frame 30 best matches sintel frame (index, PSNR dB): $("$here/match.py" "$out/a.mkv" 30 "$sintel" 60 170)"
echo "- same check on frame 70: $("$here/match.py" "$out/a.mkv" 70 "$sintel" 90 220)"
echo

echo "### B. Square camera (1080x1080)"
echo
"$nitid_cli" camera "$sintel" --device $dev --upscale off --camera-size 1080x1080 --seconds 5 > "$out/b.log" 2>&1 &
sleep 2.5; grab 1 "$out/b.mkv"; wait
echo "- the app read: $(info "$out/b.mkv")"
python3 - "$out/b.mkv" <<'PY'
import subprocess, sys
import numpy as np
r = subprocess.run(["ffmpeg","-v","error","-i",sys.argv[1],"-frames:v","1","-f","rawvideo","-pix_fmt","gray","-"],capture_output=True,check=True).stdout
y = np.frombuffer(r,np.uint8).reshape(1080,1080)
bar = (y.max(axis=1) <= 17)  # bars are exact black (Y 16)
pic = np.where(~bar)[0]
print(f"- rows with picture: {pic.min()}..{pic.max()} ({pic.max()-pic.min()+1} rows; 16:9 at 1080 wide = 608), black bars above / below: {pic.min()} / {1079-pic.max()} rows")
PY
ffmpeg -v error -y -i "$out/b.mkv" -frames:v 1 -vf scale=360:-1 "$here/camera-square.png"
echo

echo "### C. The player into the camera (sintel, 1920x1080 window, VFX frame gen per refresh, 10 s; pause 4..7 s)"
echo
echo "| Camera | Missed refreshes | App read (frames, rate) |"
echo "|---|---|---|"
for cam in off on off on; do
  args=(--width 1920 --height 1080 --start 14 --frame-gen medium --no-audio --quit-after 10)
  if [ $cam = on ]; then
    args+=(--camera $dev --test-pause 4:3)
    timeout 60 "$nitid" "$sintel" "${args[@]}" > "$out/c.log" 2>&1 &
    sleep 2.5; grab 6 "$out/c.mkv"; wait
    echo "| on | $(grep -oP '[0-9]+(?= missed refreshes)' "$out/c.log" | tail -1) | $(info "$out/c.mkv" | cut -d, -f4) frames, $(rate "$out/c.mkv") fps |"
  else
    timeout 60 "$nitid" "$sintel" "${args[@]}" > "$out/c.log" 2>&1
    echo "| off | $(grep -oP '[0-9]+(?= missed refreshes)' "$out/c.log" | tail -1) | |"
  fi
done
echo
echo "- while paused (about 4..7 s of the run, so 1.5..4.5 s of the capture) the camera kept sending: largest gap between frames the app got: $(ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$out/c.mkv" | sort -g | awk 'NR>1{d=$1-p; if(d>m)m=d} {p=$1} END{printf "%.0f ms", m*1000}')"
echo

echo "### D. Live input into the camera (synthetic 1280x720 60 fps test pattern on PipeWire)"
echo
if declare -f gst_source >/dev/null; then
  gst_source nitid-cam-test 25 ball 1280x720 60
  timeout 40 "$nitid" --pipewire nitid-cam-test --camera $dev --quit-after 9 > "$out/d.log" 2>&1 &
  sleep 3; grab 4 "$out/d.mkv"; wait
  echo "- $(grep -oP '^Live:.*' "$out/d.log" | cut -c1-80)"
  echo "- the app read: $(info "$out/d.mkv") at $(rate "$out/d.mkv") fps"
  ffmpeg -v error -y -i "$out/d.mkv" -frames:v 1 -vf "select=eq(n\,60),scale=480:-1" "$here/camera-live.png"
else
  echo "(no GStreamer test pattern helper)"
fi
echo

echo "### E. Errors"
echo '```'
"$nitid_cli" camera "$sintel" --device /dev/null --seconds 1 2>&1 | tail -1
"$nitid_cli" camera "$sintel" --device /dev/video99 --seconds 1 2>&1 | tail -1
echo '```'
