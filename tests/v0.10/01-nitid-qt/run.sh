#!/usr/bin/env bash
# 0.10 step 1: nitid-qt, the player with a Qt Quick interface, against nitid (the same player logic, apps/core).
#  A. Text: --help (only the program's name differs) and --keys.
#  B. Picture (no controls): nitid-qt's window picture against nitid's, bit for bit: video, VSR upscaling, compare.
#  C. A scripted run (keys for player and app actions, two presets, recording on / off, panels, a pause, a seek):
#     the terminal output, numbers masked, against nitid's.
#  D. The interface: panels opened by keys (P, I, F1), Nitid's own window images (Qt's grab of its window).
#  E. Pacing at the display refresh, frame generation per refresh and off, two runs each.
#  F. Recording (--record): frames, size, sound.
#  G. Live input (PipeWire test pattern): frames in / out, delay.
#  H. Fullscreen and back (F11) and the panels while playing, with Vulkan validation.
#  I. DLSS 5, two layers (needs the DLL from nitid-setup-dlss5).
set -uo pipefail
source "$(dirname "$0")/../../v0.4/common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
qt="$root/build/apps/nitid-qt/nitid-qt"
[ -x "$qt" ] || { echo "build nitid-qt first (Qt 6.7+)"; exit 1; }
out=/tmp/nitid-v010-01
rm -rf "$out"; mkdir -p "$out/config/nitid"
export XDG_CONFIG_HOME="$out/config"
export NITID_DLSS5_DLL="${NITID_DLSS5_DLL:-${XDG_DATA_HOME:-$HOME/.local/share}/nitid/dlss5/nvngx_dlssnr.dll}"
sintel="$media/sintel_trailer-1080p.mp4"
same() { cmp -s "$1" "$2" && echo "identical" || echo "**DIFFERENT**"; }
echo "nitid $("$nitid" --version), nitid-qt $("$qt" --version), Qt $(pacman -Q qt6-declarative 2>/dev/null | cut -d' ' -f2)"
echo

echo "### A. Text"
echo
"$nitid" --help >"$out/help.nitid" 2>&1; "$qt" --help | sed 's/nitid-qt/nitid/g' >"$out/help.qt" 2>&1
"$nitid" --keys >"$out/keys.nitid" 2>&1; "$qt" --keys >"$out/keys.qt" 2>&1
echo "| Output | nitid vs nitid-qt |"
echo "|---|---|"
echo "| --help (program name replaced) | $(same "$out/help.nitid" "$out/help.qt") ($(wc -l <"$out/help.qt") lines) |"
echo "| --keys | $(same "$out/keys.nitid" "$out/keys.qt") |"
echo

echo "### B. Picture without controls (--capture-at; frame generation off)"
echo
echo "| Case | nitid vs nitid-qt |"
echo "|---|---|"
pic() {  # pic <label> <file> <WxH> <args...>
  local label=$1 file=$2 size=$3; shift 3
  local n; n=$(echo "$label" | tr -c 'a-z0-9' '_')
  timeout 90 "$nitid" "$file" --width "${size%x*}" --height "${size#*x}" --no-audio --frame-gen off --capture-at 3.5 --capture-prefix "$out/$n.nitid" "$@" >/dev/null 2>&1
  timeout 90 "$qt" "$file" --width "${size%x*}" --height "${size#*x}" --no-audio --frame-gen off --capture-at 3.5 --capture-prefix "$out/$n.qt" "$@" >/dev/null 2>&1
  local a="$out/$n.nitid_3.50s.ppm" b="$out/$n.qt_3.50s.ppm"
  if [ -f "$a" ] && [ -f "$b" ]; then
    cmp -s "$a" "$b" && echo "| $label | identical (bit for bit) |" || echo "| $label | different, PSNR $(psnr "$a" "$b") dB |"
  else
    echo "| $label | **missing image** |"
  fi
}
pic "sintel 1080p in 1280x720 (letterboxed)" "$sintel" 1280x720 --start 3
pic "540p, VSR high to 1280x720" "$media/lq_540p.mp4" 1280x720
pic "compare view, FSR, split 0.3" "$sintel" 1280x720 --start 3 --compare --compare-split 0.3 --upscale fsr
echo

echo "### C. Scripted run: terminal output (numbers masked)"
echo
"$nitid_cli" presets save Film --adjust contrast=1.1 >/dev/null 2>&1
"$nitid_cli" presets save Clean --upscale fsr >/dev/null 2>&1
# The windows take the keyboard focus: don't type while this runs.
keys=(--test-key 1:V 1.5:B 2:G 2.5:H 3:X 3.5:C 4:K 4.5:K 5:F9 7:F9 7.5:P 8:I 8.5:Tab 9:F1 9.5:S 10:N 10.5:M 11:, 11.5:.)
for v in nitid qt; do
  bin=$nitid; [ $v = qt ] && bin=$qt
  timeout 90 "$bin" "$sintel" --width 1280 --height 720 --no-audio --start 10 --quit-after 13 --record-dir "$out/rec.$v" \
    "${keys[@]}" --test-seek 12:20 --test-pause 6:0.5 >"$out/run.$v.log" 2>&1
  sed -E "s#rec\.$v/#rec/#g; s/nitid-[0-9-]+\.mkv/nitid-DATE.mkv/g; s/[0-9]+(\.[0-9]+)?/N/g" "$out/run.$v.log" >"$out/run.$v.masked"
done
echo "| Lines (nitid / nitid-qt) | Masked output | Keys acted (nitid-qt) |"
echo "|---|---|---|"
echo "| $(wc -l <"$out/run.nitid.log") / $(wc -l <"$out/run.qt.log") | $(same "$out/run.nitid.masked" "$out/run.qt.masked") | $(grep -c '^test key' "$out/run.qt.log") of $((${#keys[@]} - 1)) |"
if ! cmp -s "$out/run.nitid.masked" "$out/run.qt.masked"; then
  echo; echo '```diff'; diff "$out/run.nitid.masked" "$out/run.qt.masked" | head -30; echo '```'
fi
echo
echo "nitid-qt's lines (presets, recording, keys):"
echo '```'
grep -E '^(Preset|Recording|test key|test seek|test pause)' "$out/run.qt.log"
echo '```'
echo

echo "### D. The interface (panels opened by keys; Qt's grab of Nitid's window)"
echo
timeout 90 "$qt" "$sintel" --width 1600 --height 900 --no-audio --start 14 --ui on --quit-after 8 \
  --test-key 0.5:P 1:I --capture-at 15.5 --capture-prefix "$out/ui1" >"$out/ui1.log" 2>&1
timeout 90 "$qt" "$sintel" --width 1600 --height 900 --no-audio --start 14 --ui on --quit-after 8 --enhance dlss5 \
  --enhance-layer default --enhance-layer style=cinematic --test-key 0.5:P --capture-at 18 --capture-prefix "$out/ui2" >"$out/ui2.log" 2>&1
timeout 90 "$qt" "$sintel" --width 1600 --height 900 --no-audio --start 14 --ui on --quit-after 8 \
  --test-key 0.5:F1 --capture-at 15.5 --capture-prefix "$out/ui3" >"$out/ui3.log" 2>&1
timeout 90 "$qt" --width 1280 --height 720 --ui on --quit-after 3 >"$out/ui4.log" 2>&1; rc4=$?
for n in 1 2 3; do
  f=$(ls "$out"/ui${n}_*.ppm 2>/dev/null | head -1)
  [ -n "$f" ] && ffmpeg -hide_banner -loglevel error -y -i "$f" -q:v 3 "$here/interface-$n.jpg"
done
echo "| Image | What it shows | Saved |"
echo "|---|---|---|"
echo "| interface-1.jpg | settings (P) and stats (I) panels, control bar | $([ -f "$here/interface-1.jpg" ] && echo yes || echo **no**) |"
echo "| interface-2.jpg | settings with two DLSS 5 layers (tabs) | $([ -f "$here/interface-2.jpg" ] && echo yes || echo **no**) |"
echo "| interface-3.jpg | the keys panel (F1) | $([ -f "$here/interface-3.jpg" ] && echo yes || echo **no**) |"
echo "| (no file) | the open screen, 3 s | exit $rc4 |"
echo

echo "### E. Pacing (sintel 1080p from 12 s, 1280x720, 12 s)"
echo
echo "nitid: missed refreshes from present-wait; nitid-qt: gaps > 1.5 refreshes between its frames (Qt owns the swapchain)."
echo
echo "| App | Frame generation | Run | Display fps | Missed refreshes | Output frames (generated) |"
echo "|---|---|---|---|---|---|"
for r in 1 2; do
  for fg in "per refresh:medium" "off:off"; do
    for v in nitid qt; do
      bin=$nitid; label=nitid; [ $v = qt ] && bin=$qt && label=nitid-qt
      timeout 60 "$bin" "$sintel" --width 1280 --height 720 --no-audio --start 12 --quit-after 12 --frame-gen "${fg#*:}" >"$out/pace.log" 2>&1
      log="$out/pace.log"
      echo "| $label | ${fg%%:*} | $r | $(field 'Display:\s+\K[0-9.]+(?= fps)') | $(field '[0-9]+(?= missed refreshes)') | $(field 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)') |"
    done
  done
done
echo

echo "### F. Recording (--record, sintel from 14 s, 6 s, VSR + frame gen per refresh, sound)"
echo
echo "| App | Frames | Size | Duration | Sound |"
echo "|---|---|---|---|---|"
for v in nitid qt; do
  bin=$nitid; label=nitid; [ $v = qt ] && bin=$qt && label=nitid-qt
  timeout 60 "$bin" "$sintel" --width 1280 --height 720 --start 14 --record "$out/rec-$v.mkv" --quit-after 6 --volume 0.2 >/dev/null 2>&1
  f="$out/rec-$v.mkv"
  if [ -f "$f" ]; then
    echo "| $label | $(ffprobe -v error -count_packets -select_streams v:0 -show_entries stream=nb_read_packets -of csv=p=0 "$f") | $(ffprobe -v error -select_streams v:0 -show_entries stream=width,height -of csv=s=x:p=0 "$f") | $(printf '%.2f' "$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$f")") s | $(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name -of csv=p=0 "$f") |"
  else
    echo "| $label | **no file** | | | |"
  fi
done
echo

echo "### G. Live input (PipeWire test pattern 1280x720 at 60 fps, 10 s)"
echo
echo "| App | Frames in | Output frames | Capture -> screen | Display fps | Missed refreshes |"
echo "|---|---|---|---|---|---|"
for v in nitid qt; do
  bin=$nitid; label=nitid; [ $v = qt ] && bin=$qt && label=nitid-qt
  gst_source nitid-v010-src 20 ball 1280x720 60
  timeout 40 "$bin" --pipewire nitid-v010-src --width 1280 --height 720 --quit-after 10 >"$out/live.log" 2>&1
  log="$out/live.log"
  echo "| $label | $(field 'Live:.*\| \K[0-9.]+(?= fps arriving)') fps | $(field 'Played:.*?, \K[0-9]+ output frames') | $(field 'capture -> screen \K[0-9.]+ ms') | $(field 'Display:\s+\K[0-9.]+(?= fps)') | $(field '[0-9]+(?= missed refreshes)') |"
  sleep 9
done
echo

echo "### H. Fullscreen and back, panels while playing (validation on)"
echo
timeout 90 "$qt" "$sintel" --width 1280 --height 720 --no-audio --start 14 --ui on --quit-after 9 --validation \
  --test-key 1:P 2:F11 4:I 5:F11 6:Tab 7:Tab >"$out/fs.log" 2>&1
rc=$?
nv=$(grep -oE 'VUID-[A-Za-z0-9_-]+' "$out/fs.log" | grep -vc 'VUID-VkImageCreateInfo-initialLayout-12478'); qv=$(grep -c 'VUID-VkImageCreateInfo-initialLayout-12478' "$out/fs.log")
log="$out/fs.log"
echo "| Exit code | Keys acted | Output frames | Validation: Nitid's / Qt 6.12.0's PREINITIALIZED | Missed refreshes |"
echo "|---|---|---|---|---|"
echo "| $rc | $(grep -c '^test key' "$out/fs.log") of 6 | $(field 'Played:.*?, \K[0-9]+ output frames') | $nv / $qv | $(field '[0-9]+(?= missed refreshes)') |"
echo

echo "### I. DLSS 5, two layers (default + cinematic), 10 s"
echo
if [ -f "$NITID_DLSS5_DLL" ]; then
  for v in nitid qt; do
    bin=$nitid; label=nitid; [ $v = qt ] && bin=$qt && label=nitid-qt
    timeout 90 "$bin" "$sintel" --width 1280 --height 720 --no-audio --start 14 --quit-after 10 --enhance-layer default --enhance-layer style=cinematic >"$out/d5.log" 2>&1
    log="$out/d5.log"
    echo "- $label: $(grep -oP 'Enhance:\s+\K.*' "$log" | tail -1); $(field 'Display:\s+\K[0-9.]+ fps measured, [0-9]+ missed refreshes')"
  done
  sleep 1; echo "- helper processes left: $(pgrep -fc '[n]itid-dlss5-helper' || true)"
else
  echo "skipped: no nvngx_dlssnr.dll"
fi
