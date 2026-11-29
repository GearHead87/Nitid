#!/usr/bin/env bash
# 0.9 step 1: the player logic moved into a shared library (apps/core: Player, options, keys, stats text).
# nitid must behave exactly as before: the new binary against a 0.8.0 one ($NITID_BASELINE, default
# /tmp/nitid-baseline/nitid, built from v0.8.0 against the same libnitid).
#  A. Text: --help, --keys (defaults, and a keys.conf with changes and mistakes), option mistakes.
#  B. Window images (Nitid's own, --capture-at): video only; on-screen controls with the settings and help panels.
#  C. A scripted run (keys for player and app actions, seeks, a pause, the next preset, recording on / off,
#     panels): the terminal output, numbers masked, must be the same line for line.
#  D. The recording that run made: same length and frame count.
set -uo pipefail
source "$(dirname "$0")/../../v0.1/common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
old="${NITID_BASELINE:-/tmp/nitid-baseline/nitid}"
new="$nitid"
[ -x "$old" ] || { echo "no baseline binary at $old (build v0.8.0's apps/nitid and copy it there)"; exit 1; }
out=/tmp/nitid-v09-01
rm -rf "$out"; mkdir -p "$out/config/nitid"
export XDG_CONFIG_HOME="$out/config"
sintel="$media/sintel_trailer-1080p.mp4"
same() { cmp -s "$1" "$2" && echo "identical" || echo "**DIFFERENT**"; }

echo "Baseline: $("$old" --version), new: $("$new" --version)"
echo
echo "### A. Text"
echo
echo "| Output | Result |"
echo "|---|---|"
"$old" --help >"$out/help.old" 2>&1; "$new" --help >"$out/help.new" 2>&1
echo "| --help | $(same "$out/help.old" "$out/help.new") ($(wc -l <"$out/help.new") lines) |"
"$old" --keys >"$out/keys.old" 2>&1; "$new" --keys >"$out/keys.new" 2>&1
echo "| --keys (defaults) | $(same "$out/keys.old" "$out/keys.new") |"
cat >"$out/config/nitid/keys.conf" <<'CONF'
frame-gen = A
upscaler = U, V
fullscreen = none
next-preset = R
glow = Z
pause = NoSuchKey
CONF
"$old" --keys >"$out/keys2.old" 2>&1; "$new" --keys >"$out/keys2.new" 2>&1
echo "| --keys (keys.conf with changes and 2 mistakes) | $(same "$out/keys2.old" "$out/keys2.new") ($(grep -c '^keys:' "$out/keys2.new") warnings) |"
rm "$out/config/nitid/keys.conf"
"$old" --upscale nope "$sintel" >"$out/bad1.old" 2>&1; a=$?; "$new" --upscale nope "$sintel" >"$out/bad1.new" 2>&1; b=$?
echo "| --upscale nope (exit $a / $b) | $(same "$out/bad1.old" "$out/bad1.new") |"
"$old" --camera-size big "$sintel" >"$out/bad2.old" 2>&1; a=$?; "$new" --camera-size big "$sintel" >"$out/bad2.new" 2>&1; b=$?
echo "| --camera-size big (exit $a / $b) | $(same "$out/bad2.old" "$out/bad2.new") |"
"$old" --test-key nocolon "$sintel" >"$out/bad3.old" 2>&1; a=$?; "$new" --test-key nocolon "$sintel" >"$out/bad3.new" 2>&1; b=$?
echo "| --test-key nocolon (exit $a / $b) | $(same "$out/bad3.old" "$out/bad3.new") |"
echo

echo "### B. Window images (sintel 1080p, 1280x720 window, frame generation off)"
echo
echo "| Image | Result |"
echo "|---|---|"
shot() {  # shot <name> <args...>
  local n=$1; shift
  for v in old new; do
    local bin=$old; [ $v = new ] && bin=$new
    timeout 90 "$bin" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --start 14 --capture-at 14.5 \
      --capture-prefix "$out/$n.$v" "$@" >"$out/$n.$v.log" 2>&1
  done
  local a="$out/$n.old_14.50s.ppm" b="$out/$n.new_14.50s.ppm"
  if [ -f "$a" ] && [ -f "$b" ]; then
    echo "| $n | $(same "$a" "$b") (PSNR $(psnr "$a" "$b")) |"
  else
    echo "| $n | **missing image** |"
  fi
}
shot video
shot controls --ui on --test-panel settings --test-panel help
shot compare --compare --compare-split 0.3 --upscale fsr
ffmpeg -hide_banner -loglevel error -y -i "$out/controls.new_14.50s.ppm" -q:v 3 "$here/controls-new-14.5.jpg"
echo
echo "controls-new-14.5.jpg: the new build's window with the settings and help panels (Nitid's own window image)."
echo

echo "### C. Scripted run (terminal output, numbers masked)"
echo
"$nitid_cli" presets save Film --adjust contrast=1.1 >/dev/null 2>&1
"$nitid_cli" presets save Clean --upscale fsr >/dev/null 2>&1
# The window takes the keyboard focus: don't type while this runs (a real key press reaches it too).
keys=(--test-key 1:V 1.5:B 2:G 2.5:H 3:X 3.5:C 4:K 4.5:K 5:F9 7:F9 7.5:P 8:I 8.5:Tab 9:F1 9.5:S 10:N 10.5:M 11:, 11.5:.)
for v in old new; do
  bin=$old; [ $v = new ] && bin=$new
  timeout 90 "$bin" "$sintel" --width 1280 --height 720 --no-audio --start 10 --quit-after 13 --record-dir "$out/rec.$v" \
    "${keys[@]}" --test-seek 12:20 --test-pause 6:0.5 >"$out/run.$v.log" 2>&1
  # mask numbers, the recordings folder and the recording's file name (it holds the time of day)
  sed -E "s#rec\.$v/#rec/#g; s/nitid-[0-9-]+\.mkv/nitid-DATE.mkv/g; s/[0-9]+(\.[0-9]+)?/N/g" "$out/run.$v.log" >"$out/run.$v.masked"
done
echo "| Lines (old / new) | Masked output | Actions seen (test keys) |"
echo "|---|---|---|"
echo "| $(wc -l <"$out/run.old.log") / $(wc -l <"$out/run.new.log") | $(same "$out/run.old.masked" "$out/run.new.masked") | $(grep -c '^test key' "$out/run.new.log") of $((${#keys[@]} - 1)) |"
if ! cmp -s "$out/run.old.masked" "$out/run.new.masked"; then
  echo; echo '```diff'; diff "$out/run.old.masked" "$out/run.new.masked" | head -40; echo '```'
fi
echo
echo "Lines from the new run (presets, recording, keys):"
echo '```'
grep -E '^(Preset|Recording|test key|test seek|test pause|Opened)' "$out/run.new.log"
echo '```'
echo

echo "### D. The recording from run C"
echo
echo "| Build | File | Frames | Duration |"
echo "|---|---|---|---|"
for v in old new; do
  f=$(ls "$out/rec.$v"/*.mkv 2>/dev/null | head -1)
  if [ -n "$f" ]; then
    fr=$(ffprobe -v error -count_packets -select_streams v:0 -show_entries stream=nb_read_packets -of csv=p=0 "$f")
    du=$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f")
    echo "| $v | $(basename "$f" | sed -E 's/[0-9]{6}\.mkv/HHMMSS.mkv/') | $fr | $(printf '%.2f' "$du") s |"
  else
    echo "| $v | **none** | | |"
  fi
done
