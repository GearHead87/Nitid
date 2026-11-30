#!/usr/bin/env bash
# 0.10 step 3: the virtual camera sets up its own device (the desktop's password prompt, through polkit).
#
#   tests/v0.10/03-camera-setup/run.sh state
#   [QUIT_AFTER=s] tests/v0.10/03-camera-setup/run.sh app <nitid|nitid-qt> [binary] [extra player options]
#
# state: is the driver (v4l2loopback) loaded, which devices it has, what this user can open.
# app:   plays sintel, presses F10 after 2 s and waits up to 120 s for the camera to start or for a message. Someone
#        at the computer answers the password prompt (the password, or Cancel). Then FFmpeg reads the camera for 2 s,
#        as an app would. Reports what the player printed, how long it waited, whether it kept playing while the
#        prompt was open (its stats line every second), and what FFmpeg read.
# QUIT_AFTER=8: the player quits while the prompt is still open (it should close the prompt and exit at once).
# Loading / unloading the driver between cases (sudo) is done outside this script; see NOTES.md.
set -uo pipefail
root=$(cd "$(dirname "$0")/../../.." && pwd)
video="$root/results/media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v010-03
mkdir -p "$out"

state() {
  if [ -d /sys/module/v4l2loopback ]; then
    echo "- driver: loaded ($(cat /sys/module/v4l2loopback/version 2>/dev/null))"
  else
    echo "- driver: not loaded"
  fi
  local any=0
  for d in /sys/class/video4linux/video*; do
    [ -e "$d" ] || continue
    local dev=/dev/$(basename "$d") access=no
    [ -r "$dev" ] && [ -w "$dev" ] && access=yes
    echo "- $dev: \"$(cat "$d/name")\" (this user can open it: $access)"
    any=1
  done
  [ $any = 1 ] || echo "- no video devices"
}

case "${1:-}" in
  state) state ;;
  app)
    app=${2:?nitid or nitid-qt}; shift 2
    bin=$root/build/apps/$app/$app
    if [ $# -gt 0 ] && [[ $1 != -* ]]; then bin=$1; shift; fi
    bin=$(realpath "$bin")
    tag="$app-$(date +%H%M%S)"
    log="$out/$tag.log"
    echo "#### $app ($("$bin" --version)), $(date '+%F %T')"
    echo
    echo "Before:"
    state
    echo
    t0=$(date +%s.%N)
    XDG_CONFIG_HOME="$out/config" stdbuf -oL -eL "$bin" "$video" --width 1280 --height 720 --no-audio --stats \
      --quit-after "${QUIT_AFTER:-150}" --test-key 2:F10 "$@" >"$log" 2>&1 &
    pid=$!
    result=timeout
    for _ in $(seq 1220); do
      sleep 0.1
      if grep -q '^Virtual camera on' "$log"; then result=on; break; fi
      if grep -qE '^virtual camera:|^Virtual camera: (v4l2|the virtual)|can.t open|not a v4l2loopback' "$log"; then result=message; break; fi
      kill -0 $pid 2>/dev/null || { result="exited (code $(wait $pid; echo $?))"; break; }
    done
    t1=$(date +%s.%N)
    if [ "$result" = on ]; then
      dev=$(grep -oP '^Virtual camera on: \K/dev/video\d+' "$log")
      sleep 1
      timeout 10 ffmpeg -v error -y -f v4l2 -i "$dev" -t 2 -c:v ffv1 "$out/$tag.mkv" 2>&1 | tail -2
      read_info=$(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=width,height,pix_fmt,nb_read_packets -of csv=p=0 "$out/$tag.mkv")
    fi
    kill -INT $pid 2>/dev/null; sleep 2; kill $pid 2>/dev/null; wait $pid 2>/dev/null
    # Stats lines between F10 ("asking for permission", or the first camera line) and the result: one a second
    # means the player kept playing while the prompt was open.
    asked=$(grep -n 'asking for permission' "$log" | head -1 | cut -d: -f1)
    done_at=$(grep -nE '^Virtual camera on|^virtual camera:|^Virtual camera: (v4l2|the)' "$log" | head -1 | cut -d: -f1)
    echo "Player said:"
    echo '```'
    grep -iE 'camera' "$log"
    echo '```'
    echo
    printf -- "- result: %s after %.1f s from start (F10 at 2 s)\n" "$result" "$(awk "BEGIN{print $t1 - $t0}")"
    if [ -n "$asked" ] && [ -n "$done_at" ]; then
      sed -n "${asked},${done_at}p" "$log" | grep '^t=' | awk -F' [|] ' '
        { for (i = 1; i <= NF; i++) { if ($i ~ /^out /) { split($i, a, " "); f = a[2] + 0 } if ($i ~ /^missed refreshes /) { split($i, b, " "); m = b[3] + 0 } }
          n++; if (n == 1 || f < lo) lo = f; if (f > hi) hi = f; if (n == 1) m0 = m; m1 = m }
        END { if (n) printf "- while the prompt was open: %d stats lines (one a second), %.1f..%.1f fps out, %d missed refreshes\n", n, lo, hi, m1 - m0
              else print "- while the prompt was open: no stats lines" }' 
    fi
    [ "$result" = on ] && echo "- FFmpeg read from $dev: $read_info (width, height, format, frames in 2 s)"
    echo
    echo "After:"
    state
    echo
    ;;
  *) sed -n 2,12p "$0"; exit 1 ;;
esac
