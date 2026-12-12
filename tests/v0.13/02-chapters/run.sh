#!/usr/bin/env bash
# 0.13 step 2: chapters in nitid and nitid-qt. Sound to a private null sink (pactl, no root), never the speakers.
#
#   tests/v0.13/02-chapters/run.sh [bin dir]     (default: the developer build's apps)
#
#  A. The chapters read from the file (count, times, names as shown).
#  B. Keys ' (next) and ; (previous) in both players: where each press lands, the last chapter, back to the start of
#     the chapter after 3 s in it, the chapter before near its start.
#  C. A file without chapters.
#  D. Window captures (Nitid's own window only): the seek bar's chapter marks, the Playlist panel's chapter list.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then nitid="$1/nitid"; qt="$1/nitid-qt"
else nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; fi
media="$root/results/media/v0.13"
[ -f "$media/tracks.mkv" ] || "$here/../make-media.sh" > /dev/null
out=/tmp/nitid-v013-02
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then echo "a GPU program is running (a game?): not running"; exit 1; fi
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
trap 'pactl unload-module $mod' EXIT
export PIPEWIRE_NODE=$sink
fail=0

echo "## nitid $("$nitid" --version), $(date -I)"
echo
echo "### A. The chapters of tracks.mkv"
echo
echo "FFmpeg: $(ffprobe -v error -show_entries chapter=start_time:chapter_tags=title -of csv=p=0 "$media/tracks.mkv" | awk -F, '{printf "%s%.0f s \"%s\"", (NR>1 ? ", " : ""), $1, $2}')"
echo
timeout 60 "$nitid" "$media/tracks.mkv" --no-folder --width 640 --height 360 --quit-after 1 > "$out/a.log" 2>&1
echo "nitid: $(grep -E '^Chapters:' "$out/a.log")"
echo
echo "### B. Keys: ' at 1, 2, 3, 4 s of the run; ; at 5, 9, 9.5 s"
echo
expected="Chapter: Chapter 2: The Middle at 0:06|Chapter: Chapter 3 at 0:12|Chapter: Chapter 04 - End at 0:18|Chapters: this is the last one|Chapter: Chapter 3 at 0:12|Chapter: Chapter 3 at 0:12|Chapter: Chapter 2: The Middle at 0:06"
echo "Expected: $(echo "$expected" | sed 's/|/; /g')"
echo
echo "| App | Each press: position before -> what happened | |"; echo "|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 60 "$bin" "$media/tracks.mkv" --no-folder --width 960 --height 540 --quit-after 10.5 \
    --test-key "1:'" --test-key "2:'" --test-key "3:'" --test-key "4:'" --test-key "5:;" --test-key "9:;" --test-key "9.5:;" > "$out/b_$app.log" 2>&1
  got=$(grep -E "^Chapter|^Chapters:" "$out/b_$app.log" | grep -v "^Chapters: [0-9]" | paste -sd'|')
  presses=$(awk '/^test key/{k=$3; p=$5} /^Chapter|^Chapters: [a-z]/{if (k!="") {printf "%s%s %.1f s -> %s", n++?"; ":"", k, p, $0; k=""}}' "$out/b_$app.log")
  ok=❌; [ "$got" = "$expected" ] && ok=✅ || fail=1
  echo "| $app | $presses | $ok |"
done
echo

echo "### C. A file without chapters (long.mp4): ' at 1 s"
echo
timeout 60 "$nitid" "$media/long.mp4" --no-folder --width 640 --height 360 --quit-after 2 --test-key "1:'" > "$out/c.log" 2>&1
got=$(grep -E "^Chapters" "$out/c.log")
ok=❌; [ "$got" = "Chapters: none in this file" ] && ok=✅ || fail=1
echo "| Check | Result | |"; echo "|---|---|---|"
echo "| Printed | $got | $ok |"
echo

echo "### D. Window captures at 7.5 s: seek bar marks, Playlist panel"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 60 "$bin" "$media/tracks.mkv" --no-folder --width 1280 --height 720 --ui on --test-panel playlist --start 7 \
    --capture-at 7.5 --capture-prefix "$out/d_$app" > "$out/d_$app.log" 2>&1
  ppm=$(ls "$out"/d_${app}_*.ppm 2>/dev/null | head -1)
  if [ -n "$ppm" ]; then
    ffmpeg -v error -y -i "$ppm" -vf crop=1280:56:0:664 "$here/seekbar-$app.png"
    ffmpeg -v error -y -i "$ppm" -vf crop=440:420:0:0 "$here/panel-$app.png"
    echo "- $app: [seekbar-$app.png](seekbar-$app.png), [panel-$app.png](panel-$app.png)"
  else
    echo "- $app: ❌ no capture"; fail=1
  fi
done
echo
[ $fail = 0 ] && echo "**All passed** (D: look at the images)." || { echo "**FAILED.**"; exit 1; }
