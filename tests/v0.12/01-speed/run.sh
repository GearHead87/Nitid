#!/usr/bin/env bash
# 0.12 step 1: playback speed in nitid and nitid-qt. Window output only; the sound goes to a private null sink
# (made and removed here with pactl, no root), never to the speakers, and is analysed from there.
#
#   tests/v0.12/01-speed/run.sh [build dir]
#
#  A. Position against time at 0.25x .. 4x (the stats line once a second), A/V sync, missed refreshes.
#  B. The sound keeps its pitch: a 440 Hz tone video, recorded from the null sink, main frequency at each speed.
#  C. Changing speed while playing: keys 8 / 9 / Backspace in both apps (and the window title).
#  D. Frame generation in slow motion: generated frames per real frame.
#  E. Subtitles and seeking at 2x.   F. Recording at 2x: the file plays at normal speed (video time), sound copied.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
build=$(realpath "${1:-$root/build}")
nitid="$build/apps/nitid/nitid"; qt="$build/apps/nitid-qt/nitid-qt"
sintel="$root/results/media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v012-01
rm -rf "$out"; mkdir -p "$out/cfg"
export XDG_CONFIG_HOME="$out/cfg"
cd /tmp
ffmpeg -v error -y -f lavfi -i testsrc2=size=1280x720:rate=30 -f lavfi -i "sine=frequency=440:sample_rate=48000" -t 30 \
  -c:v libx264 -pix_fmt yuv420p -c:a aac -b:a 192k "$out/tone440.mp4"
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
trap 'pactl unload-module $mod' EXIT
export PIPEWIRE_NODE=$sink  # Nitid's sound goes to the null sink

echo "nitid $("$nitid" --version), nitid-qt $("$qt" --version), SoundTouch $(pkg-config --modversion soundtouch)"
echo

echo "### A. Position against time (Sintel, default settings: VSR + frame gen per refresh, 1280x720, 10 s)"
echo
echo "| Speed | Position after 4 s / 8 s of playing (expected) | A/V at the end | Display | Sound |"
echo "|---|---|---|---|---|"
for sp in 0.25 0.5 0.75 1 1.25 1.5 2 3 4; do
  timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --speed $sp --start 1 --quit-after 10 --stats > "$out/a_$sp.log" 2>&1
  # Stats lines are once a second; take the 4th and 8th after the first (the clock's start).
  p=$(grep -oP '^t=\K[0-9.]+' "$out/a_$sp.log" | awk 'NR==1{s=$1} NR==5{a=$1-s} NR==9{b=$1-s} END{printf "%.2f / %.2f s (%.2f / %.2f)", a, b, 4*'$sp', 8*'$sp'}')
  printf "| %sx | %s | %s | %s | %s |\n" "$sp" "$p" "$(grep -oP '^Sound: +\KA/V [^,]+' "$out/a_$sp.log")" \
    "$(grep -oP '^Display: +\K.*' "$out/a_$sp.log")" "$(grep -oP 'resyncs \d+, underruns \d+' "$out/a_$sp.log" | tail -1)"
done
echo

echo "### B. Pitch: a 440 Hz tone at each speed (recorded from the null sink)"
echo
echo "| Speed | Sound recorded | Main frequency |"; echo "|---|---|---|"
for sp in 0.25 0.5 1 1.5 2 4; do
  parec -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/b_$sp.raw" & rp=$!
  sleep 0.5
  timeout 40 "$nitid" "$out/tone440.mp4" --width 640 --height 360 --speed $sp --start 2 --quit-after 6 > "$out/b_$sp.log" 2>&1
  sleep 0.3; kill $rp; wait $rp 2>/dev/null
  python3 - "$out/b_$sp.raw" $sp <<'PY'
import sys
import numpy as np
x = np.fromfile(sys.argv[1], dtype=np.float32)
idx = np.where(np.abs(x) > 0.01)[0]
if len(idx) == 0:
    print(f"| {sys.argv[2]}x | none | - |"); sys.exit()
seg = x[idx[0] + 24000: idx[-1] - 4800][:48000 * 3]
spec = np.abs(np.fft.rfft(seg * np.hanning(len(seg))))
peak = np.fft.rfftfreq(len(seg), 1 / 48000)[np.argmax(spec)]
print(f"| {sys.argv[2]}x | {len(idx) / 48000:.1f} s | {peak:.1f} Hz |")
PY
done
echo

echo "### C. Keys while playing (8 slower, 9 faster, Backspace normal)"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  timeout 40 "$bin" "$sintel" --width 1280 --height 720 --quit-after 8 --stats --test-key 1:9 2:9 3:9 4:Backspace 5:8 6:8 > "$out/c_$app.log" 2>&1
  echo "$app:"
  echo '```'
  grep -E '^(test key|Speed )' "$out/c_$app.log"
  echo "position at the end: $(grep -oP '^t=\K[0-9.]+' "$out/c_$app.log" | tail -1) s (1-2 s at 1x, then 1.25x, 1.5x, 1.75x, 1x, 0.75x, 0.5x)"
  grep -E '^Display:|^Sound: ' "$out/c_$app.log" | tail -2
  echo '```'
done
echo

echo "### D. Slow motion: frame generation fills it (Sintel 24 fps, 165 Hz, 8 s)"
echo
echo "| Speed | Frames shown (generated) | Display |"; echo "|---|---|---|"
for sp in 1 0.5 0.25; do
  timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --speed $sp --start 20 --quit-after 8 > "$out/d_$sp.log" 2>&1
  printf "| %sx | %s | %s |\n" $sp "$(grep -oP '^Played: +\K[^,]+, [^,]+' "$out/d_$sp.log")" "$(grep -oP '^Display: +\K.*' "$out/d_$sp.log")"
done
echo

echo "### E. Subtitles and seeking at 2x"
echo
media="$root/results/media/subtitle-tests"
if [ -f "$media/ext/utf8.srt" ]; then
  timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --upscale off --speed 2 --sub "$media/ext/utf8.srt" \
    --capture-at 2.0 6.0 13.0 --capture-prefix "$out/e" > "$out/e.log" 2>&1
  timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --upscale off --sub-track off \
    --capture-at 2.0 6.0 13.0 --capture-prefix "$out/e0" > /dev/null 2>&1
  for t in 2.00 6.00 13.00; do
    echo "- at $t s of the video: $("$root/tests/v0.11/01-subtitles/img.py" diff "$out/e_${t}s.ppm" "$out/e0_${t}s.ppm") (lines: 1-4, 5-8, none at 13)"
  done
fi
timeout 40 "$nitid" "$sintel" --width 1280 --height 720 --speed 2 --quit-after 6 --stats --test-seek 2:30 > "$out/e2.log" 2>&1
echo "- seek to 30 s at 2x: $(grep -E '^test seek' "$out/e2.log"); position 3 s later: $(grep -oP '^t=\K[0-9.]+' "$out/e2.log" | tail -1) s; $(grep -oP '^Sound: +\KA/V [^,]+' "$out/e2.log")"
echo

echo "### F. Recording at 2x"
echo
timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --speed 2 --start 10 --record "$out/rec2x.mkv" --quit-after 5 > "$out/f.log" 2>&1
grep -E '^Recording' "$out/f.log"
echo "- file: $(ffprobe -v error -show_entries format=duration -of csv=p=0 "$out/rec2x.mkv") s long ($(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=nb_read_packets -of csv=p=0 "$out/rec2x.mkv") frames), sound $(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name,duration -of csv=p=0 "$out/rec2x.mkv") (5 s of playing at 2x = about 10 s of the video)"
