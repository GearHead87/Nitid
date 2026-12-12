#!/usr/bin/env bash
# 0.14 step 2: playing on while the window is minimized (what the desktop's media controls need), nitid and
# nitid-qt. The window is minimized and restored through KWin's scripting (only the test's own window). Sound to a
# private null sink (pactl, no root), never the speakers.
#
#   tests/v0.14/02-minimized/run.sh [bin dir]     (default: the developer build's apps)
#
# long.mp4 (60 s, 440 Hz) plays 4 s, is minimized for 6 s, restored, plays 4 s more.
#  A. The position goes on while minimized; the sound is heard before, during and after; A/V in sync afterwards.
#  B. A start that loads the AI models (VSR Ultra, 540p in a 1280x720 window): nitid-qt's slow first frames are not
#     taken for a hidden window.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then nitid="$1/nitid"; qt="$1/nitid-qt"
else nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; fi
media="$root/results/media/v0.13"
[ -f "$media/long.mp4" ] || "$here/../../v0.13/make-media.sh" > /dev/null
long="$media/long.mp4"
lq="$root/results/media/lq_540p.mp4"
tones="python3 $here/../../v0.13/tones.py"
out=/tmp/nitid-v014-02
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then echo "a GPU program is running (a game?): not running"; exit 1; fi
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
pid=
cleanup() { [ -n "$pid" ] && kill $pid 2>/dev/null; pactl unload-module $mod; }
trap cleanup EXIT
export PIPEWIRE_NODE=$sink
fail=0
check() {  # check <what> <got> <expected>
  if [ "$2" = "$3" ]; then echo "| $1 | $2 | ✅ |"; else echo "| $1 | $2 (expected $3) | ❌ |"; fail=1; fi
}
rec() {  # rec <name> <seconds>: records the null sink
  parec --latency-msec=50 -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/$1.raw" & local rp=$!
  sleep "$2"; kill $rp; wait $rp 2>/dev/null
}
window() {  # window <pid> true|false: minimize / restore through KWin's scripting
  echo "for (const w of workspace.windowList()) if (w.pid == $1) w.minimized = $2;" > "$out/w.js"
  local id; id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$out/w.js" nitid-test-window)
  qdbus6 org.kde.KWin /Scripting/Script$id org.kde.kwin.Script.run > /dev/null
  sleep 0.3
  qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript nitid-test-window > /dev/null
}
t_at() { grep -oP '^t=\K[0-9.]+' "$1" | sed -n "$2p"; }  # the position in the Nth stats line

echo "## nitid $("$nitid" --version), $(date -I)"
echo
echo "### A. Minimized for 6 s while playing"
echo
echo "| App | Check | Result | |"; echo "|---|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  log=$out/a_$app.log
  stdbuf -oL "$bin" "$long" --width 640 --height 360 --stats --no-resume > "$log" 2>&1 & pid=$!
  sleep 4
  rec "${app}_before" 2
  n_before=$(grep -c '^t=' "$log")
  window $pid true
  sleep 1; rec "${app}_minimized" 2; sleep 3
  n_min=$(grep -c '^t=' "$log")
  window $pid false
  sleep 3; rec "${app}_after" 2
  kill $pid; wait $pid 2>/dev/null; pid=
  # stats lines come once a second: the position in the last line before minimizing and in the last one while minimized
  p0=$(t_at "$log" "$n_before"); p1=$(t_at "$log" "$n_min")
  moved=$(awk -v a="$p0" -v b="$p1" 'BEGIN { d = b - a; print (d >= 4 && d <= 7) ? "yes" : "no (" d " s)" }')
  r() { echo "| $app | $1 | $2 | $3 |"; [ "$3" = ✅ ] || fail=1; }
  row() { if [ "$2" = "$3" ]; then r "$1" "$2" ✅; else r "$1" "$2 (expected $3)" ❌; fi; }
  row "Position goes on while minimized ($p0 → $p1 s over ~6 s)" "$moved" yes
  row "Sound: before / minimized / after" "$($tones "$out/${app}_before.raw" --main) / $($tones "$out/${app}_minimized.raw" --main) / $($tones "$out/${app}_after.raw" --main)" "440 / 440 / 440"
  last_av=$(grep -oP 'A/V \K[-+0-9.]+' "$log" | tail -1)
  row "A/V at the end, within ±20 ms" "$(awk -v a="$last_av" 'BEGIN { print (a != "" && a >= -20 && a <= 20) ? "yes" : "no" }') ($last_av ms)" "yes ($last_av ms)"
  rs=$(grep -oP 'resyncs \K[0-9]+' "$log" | tail -1)
  row "Resyncs: a few (one at the start), not a stream" "$(awk -v a="$rs" 'BEGIN { print (a != "" && a <= 3) ? "yes" : "no" }') ($rs)" "yes ($rs)"
  echo "| $app | Messages | $(grep -E '^Window' "$log" | paste -sd ';' | sed 's/;/; /g') | |"
done
echo

echo "### B. A start that loads the AI models (VSR Ultra, 540p in 1280x720)"
echo
echo "| App | First frame | Hidden-window messages | |"; echo "|---|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 90 "$bin" "$lq" --width 1280 --height 720 --upscale ultra --quit-after 5 > "$out/b_$app.log" 2>&1
  first=$(grep -oP '^First frame on screen \K[0-9.]+ s' "$out/b_$app.log")
  msgs=$(grep -c '^Window not drawn' "$out/b_$app.log")
  ok=✅; [ "$msgs" = 0 ] && [ -n "$first" ] || { ok=❌; fail=1; }
  echo "| $app | $first | $msgs | $ok |"
done
echo
[ $fail = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
