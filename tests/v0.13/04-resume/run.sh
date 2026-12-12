#!/usr/bin/env bash
# 0.13 step 4: resume where you left off, in nitid and nitid-qt. The positions go to a private XDG_STATE_HOME; the
# sound to a private null sink (pactl, no root), never the speakers.
#
#   tests/v0.13/04-resume/run.sh [bin dir]     (default: the developer build's apps)
#
# long.mp4: 60 s. Runs without test options are what a user gets from the app menu (stopped with SIGTERM, which the
# players treat like closing the window).
#  A. Left at ~25 s, reopened: continues there (both players), with the notice; Home goes back to 0.
#  B. Quit by a crash (SIGKILL) after 9 s from 30 s: the position saved every 5 s is there.
#  C. Watched to the end: forgotten. Left in the first 10 s: forgotten.
#  D. --start wins; --no-resume; test runs (--quit-after) don't resume unless --resume.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then nitid="$1/nitid"; qt="$1/nitid-qt"
else nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; fi
media="$root/results/media/v0.13"
[ -f "$media/long.mp4" ] || "$here/../make-media.sh" > /dev/null
long="$media/long.mp4"
out=/tmp/nitid-v013-04
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
store="$out/state/nitid/resume"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then echo "a GPU program is running (a game?): not running"; exit 1; fi
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
trap 'pactl unload-module $mod' EXIT
export PIPEWIRE_NODE=$sink
fail=0
check() {  # check <what> <got> <expected>
  if [ "$2" = "$3" ]; then echo "| $1 | $2 | ✅ |"; else echo "| $1 | $2 (expected $3) | ❌ |"; fail=1; fi
}
saved() { awk -F'\t' -v f="$(realpath "$long")" '!/^#/ && $4 == f {printf "%d", $2}' "$store" 2>/dev/null; }  # whole seconds
first_t() { grep -oP '^t=\K[0-9.]+' "$1" | head -1 | awk '{printf "%.0f", $1}'; }  # the position after 1 s of playing
in_range() { [ -n "$1" ] && [ "$1" -ge "$2" ] && [ "$1" -le "$3" ] && echo yes || echo "no ($1)"; }
app_run() {  # app_run <log> <seconds> <bin> <args...>: like an app-menu launch, stopped with SIGTERM
  stdbuf -oL timeout "$2" "$3" "$long" --width 640 --height 360 --stats "${@:4}" > "$1" 2>&1
}

echo "## nitid $("$nitid" --version), $(date -I)"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  rm -f "$store"
  echo "### A. $app: left at ~25 s, reopened"
  echo
  app_run "$out/a1_$app.log" 6 "$bin" --start 20
  echo "Saved: \`$(grep -v '^#' "$store" 2>/dev/null | sed "s|$root/||")\` (when, position, duration, file)"
  echo
  s1=$(saved)
  app_run "$out/a2_$app.log" 4 "$bin"
  app_run "$out/a3_$app.log" 4 "$bin" --test-key 1.5:Home
  echo "| Check | Result | |"; echo "|---|---|---|"
  check "Position saved at the SIGTERM (20 s + ~5 s played)" "$(in_range "$s1" 24 27)" yes
  check "Reopened: the notice" "$(grep -oP '^Resuming at \K[0-9:]+' "$out/a2_$app.log")" "$(printf '0:%02d' "${s1:-0}")"
  check "Reopened: playing from there (first stats line)" "$(in_range "$(first_t "$out/a2_$app.log")" "${s1:-0}" $((${s1:-0} + 3)))" yes
  check "Home at 1.5 s: back to the start (last stats line)" "$(in_range "$(grep -oP '^t=\K[0-9]+' "$out/a3_$app.log" | tail -1)" 0 3)" yes
  echo
done

echo "### B. A crash: SIGKILL 9 s after opening at --start 30 (nitid)"
echo
rm -f "$store"
stdbuf -oL timeout -s KILL 9 "$nitid" "$long" --width 640 --height 360 --start 30 > "$out/b.log" 2>&1 &
wait $! 2>/dev/null  # (no "Killed" line from bash)
echo "| Check | Result | |"; echo "|---|---|---|"
check "Saved by the last periodic save (every 5 s: ~30 + 5 s)" "$(in_range "$(saved)" 33 39)" yes
echo

echo "### C. Forgotten when finished, or left in the first 10 s"
echo
rm -f "$store"
app_run "$out/c0.log" 5 "$nitid" --start 30          # saves ~34 s
before=$(saved)
app_run "$out/c1.log" 14 "$nitid" --start 50          # plays to the end (60 s), then stays on the last frame
after_end=$(saved)
app_run "$out/c2.log" 5 "$nitid" --start 30
app_run "$out/c3.log" 5 "$nitid" --start 2            # left at ~6 s
after_start=$(saved)
echo "| Check | Result | |"; echo "|---|---|---|"
check "Saved before" "$(in_range "$before" 33 36)" yes
check "After playing to the end" "${after_end:-forgotten}" forgotten
check "After leaving it at ~6 s" "${after_start:-forgotten}" forgotten
check "The end printed" "$(grep -c '^End of video' "$out/c1.log")" 1
echo

echo "### D. --start, --no-resume, test runs"
echo
# Each run leaves an entry in place (a run that ends in the first 10 s would forget it): the --start 5 run goes last.
rm -f "$store"
app_run "$out/d0.log" 6 "$nitid" --start 20          # saves ~25 s
s0=$(saved)
timeout 60 "$nitid" "$long" --width 640 --height 360 --stats --quit-after 3 > "$out/d3.log" 2>&1
s3=$(saved)
timeout 60 "$nitid" "$long" --width 640 --height 360 --stats --quit-after 3 --resume > "$out/d4.log" 2>&1
s4=$(saved)
app_run "$out/d2.log" 4 "$nitid" --no-resume
s2=$(saved)
app_run "$out/d1.log" 4 "$nitid" --start 5
echo "| Run (saved before it) | Check | Result | |"; echo "|---|---|---|---|"
row() {  # row <run> <saved> <what> <got> <expected>
  if [ "$4" = "$5" ]; then echo "| $1 ($2 s) | $3 | $4 | ✅ |"; else echo "| $1 ($2 s) | $3 | $4 (expected $5) | ❌ |"; fail=1; fi
}
row "--quit-after 3 (a test run)" "$s0" "plays from 0" "$(in_range "$(first_t "$out/d3.log")" 0 2)" yes
row "--quit-after 3 (a test run)" "$s0" "leaves the entry alone" "$s3" "$s0"
row "--quit-after 3 --resume" "$s3" "plays from there" "$(in_range "$(first_t "$out/d4.log")" "$s3" $((s3 + 3)))" yes
row "--no-resume" "$s4" "plays from 0" "$(in_range "$(first_t "$out/d2.log")" 0 2)" yes
row "--no-resume" "$s4" "leaves the entry alone" "$s2" "$s4"
row "--start 5" "$s2" "plays from 5" "$(in_range "$(first_t "$out/d1.log")" 5 8)" yes
echo
[ $fail = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
