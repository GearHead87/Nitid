#!/usr/bin/env bash
# 0.13 step 3: the playlist in nitid and nitid-qt. Sound to a private null sink (pactl, no root), never the speakers.
#
#   tests/v0.13/03-playlist/run.sh [bin dir]     (default: the developer build's apps)
#
# results/media/v0.13/series/: "Show - Episode 1.mp4" (red, 300 Hz), "... 2.mp4" (green, 500 Hz), "... 10.mp4"
# (blue, 700 Hz), 4 s each, plus notes.txt and a hidden .partial.mp4 that must not be in the playlist.
#  A. One file opened the way the app menu / a file manager does (no test options; stopped after 14 s): its folder is
#     the playlist in episode order, and the next files play by themselves.
#  B. A folder on the command line, and files in a chosen order: they play one after another.
#  C. F8 / F7 from Episode 2 in both players: 2 -> 10 -> 2 -> 1 -> "first".
#  D. --no-folder: only that file. --no-next: stays at the end.
#  E. Window captures (Nitid's own window): |< >| buttons and the Playlist panel.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then nitid="$1/nitid"; qt="$1/nitid-qt"
else nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; fi
media="$root/results/media/v0.13"
[ -d "$media/series" ] || "$here/../make-media.sh" > /dev/null
s="$media/series"
tones="python3 $here/../tones.py"
out=/tmp/nitid-v013-03
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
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
listen() {  # listen <name> <command...>: runs it while recording the null sink
  parec -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/$1.raw" & local rp=$!
  sleep 0.4
  "${@:2}" > "$out/$1.log" 2>&1
  sleep 0.3; kill $rp; wait $rp 2>/dev/null
}
opened() { grep -oP '^Opened \K.*?(?= \()' "$1" | sed 's/Show - //; s/\.mp4//' | paste -sd',' | sed 's/,/ -> /g'; }
heard() { $tones "$1" | sed -E 's/ Hz [0-9.]+ s//g'; }

echo "## nitid $("$nitid" --version), $(date -I)"
echo
echo "Folder: $(ls -A "$s" | paste -sd',' | sed 's/,/, /g')"
echo
echo "### A. One file, opened like from the app menu (no test options; stopped with SIGTERM after 14 s)"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  listen "a_$app" stdbuf -oL timeout 14 "$bin" "$s/Show - Episode 1.mp4" --width 640 --height 360
done
echo '```'; sed -n '/^Playlist: 3 files/,/^  [ *]3 /p' "$out/a_nitid.log"; echo '```'
echo
echo "| Check | Result | |"; echo "|---|---|---|"
for app in nitid nitid-qt; do
  check "$app: files played" "$(opened "$out/a_$app.log")" "Episode 1 -> Episode 2 -> Episode 10"
  check "$app: tones heard" "$(heard "$out/a_$app.raw")" "300 -> 500 -> 700"
done
echo

echo "### B. Files and folders on the command line (with --quit-after 14)"
echo
echo "| Command line | Files played | Tones | |"; echo "|---|---|---|---|"
listen b1 timeout 60 "$nitid" "$s" --width 640 --height 360 --quit-after 14
listen b2 timeout 60 "$qt" "$s/Show - Episode 10.mp4" "$s/Show - Episode 1.mp4" --width 640 --height 360 --quit-after 14
for b in "b1|nitid series/|Episode 1 -> Episode 2 -> Episode 10|300 -> 500 -> 700" "b2|nitid-qt Episode 10.mp4 Episode 1.mp4|Episode 10 -> Episode 1|700 -> 300"; do
  IFS='|' read -r n what want_f want_t <<< "$b"
  got_f=$(opened "$out/$n.log"); got_t=$(heard "$out/$n.raw")
  ok=❌; [ "$got_f|$got_t" = "$want_f|$want_t" ] && ok=✅ || fail=1
  echo "| $what | $got_f | $got_t | $ok |"
done
echo

echo "### C. F8 / F7 from Episode 2 (F8 at 1 s, F7 at 2, 3, 4 s)"
echo
echo "| App | Files opened | Last press | |"; echo "|---|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 60 "$bin" "$s/Show - Episode 2.mp4" --width 640 --height 360 --quit-after 5 \
    --test-key 1:F8 --test-key 2:F7 --test-key 3:F7 --test-key 4:F7 > "$out/c_$app.log" 2>&1
  got=$(opened "$out/c_$app.log"); last=$(grep -oP '^Playlist: \K[a-z].*' "$out/c_$app.log")
  ok=❌; [ "$got|$last" = "Episode 2 -> Episode 10 -> Episode 2 -> Episode 1|this is the first file in the playlist" ] && ok=✅ || fail=1
  echo "| $app | $got | $last | $ok |"
done
echo

echo "### D. --no-folder and --no-next"
echo
timeout 60 "$nitid" "$s/Show - Episode 2.mp4" --no-folder --width 640 --height 360 --quit-after 2 --test-key 1:F8 > "$out/d1.log" 2>&1
timeout 60 "$nitid" "$s/Show - Episode 1.mp4" "$s/Show - Episode 2.mp4" --no-next --width 640 --height 360 --quit-after 7 > "$out/d2.log" 2>&1
echo "| Check | Result | |"; echo "|---|---|---|"
check "--no-folder, F8" "$(grep -E '^No other files' "$out/d1.log")" "No other files in the playlist"
check "--no-next: files played" "$(opened "$out/d2.log")" "Episode 1"
echo

echo "### E. Window captures (Nitid's own window): Episode 2 at 1 s, Playlist panel open"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 60 "$bin" "$s/Show - Episode 2.mp4" --width 1280 --height 720 --ui on --test-panel playlist --capture-at 1 \
    --capture-prefix "$out/e_$app" > "$out/e_$app.log" 2>&1
  ppm=$(ls "$out"/e_${app}_*.ppm 2>/dev/null | head -1)
  if [ -n "$ppm" ]; then
    ffmpeg -v error -y -i "$ppm" -vf crop=1280:56:0:664 "$here/bar-$app.png"
    ffmpeg -v error -y -i "$ppm" -vf crop=440:300:0:0 "$here/panel-$app.png"
    echo "- $app: [bar-$app.png](bar-$app.png), [panel-$app.png](panel-$app.png)"
  else
    echo "- $app: ❌ no capture"; fail=1
  fi
done
echo
[ $fail = 0 ] && echo "**All passed** (E: look at the images)." || { echo "**FAILED.**"; exit 1; }
