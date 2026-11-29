#!/usr/bin/env bash
# 0.6 step 2: what DLSS 5 does to real video, and where it should run.
#  A. Looks: Nitid's own window images (--capture-at) of sintel 1080p at four moments, DLSS 5 off / default / natural /
#     cinematic / default at 50%. Saved as crops (look-<time>.jpg) for the user to judge.
#  B. Flicker: 96 frames (a face close-up, then a cut and a slow shot), lossless. How much each frame differs from the
#     previous one (PSNR between consecutive frames), with DLSS 5 and without. Lower = more change frame to frame.
#  C. Before or after upscaling (1080p -> 4K, VSR high): cost of each, and how different the two pictures are.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
sintel="$media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v06-02
rm -rf "$out"; mkdir -p "$out"
bench() { "$nitid_cli" bench "$@" 2>/dev/null; }

echo "### A. Looks (window images, sintel 1080p in a 1920x1080 window, no upscaling, no frame generation)"
echo
times=(14.5 20 32 38)
looks=("off:off" "default:dlss5" "natural:dlss5-natural" "cinematic:dlss5-cinematic" "default-50:dlss5")
for l in "${looks[@]}"; do
  name=${l%%:*} e=${l#*:}
  extra=(); [ "$name" = default-50 ] && extra=(--enhance-intensity 0.5)
  timeout 120 "$nitid" "$sintel" --width 1920 --height 1080 --upscale off --frame-gen off --enhance "$e" "${extra[@]}" \
    --no-audio --capture-at "${times[@]}" --capture-prefix "$out/$name" >"$out/$name.log" 2>&1
  echo "- $name: $(ls "$out"/"$name"_*.ppm 2>/dev/null | wc -l) images, $(grep -m1 -oE 'DLSS 5: ready.*' "$out/$name.log" || echo 'DLSS 5 not used')"
done
# One crop per moment: off | default | natural | cinematic | default 50%
crop="crop=800:600:560:240,scale=480:-1"
for t in "${times[@]}"; do
  in=() f=""
  i=0
  for l in "${looks[@]}"; do
    n=${l%%:*}
    p=$(ls "$out"/"${n}"_"${t}"*s.ppm 2>/dev/null | head -1)
    [ -n "$p" ] || continue
    in+=(-i "$p"); f="$f[$i]$crop[v$i];"; i=$((i + 1))
  done
  [ $i -eq ${#looks[@]} ] || { echo "- $t s: missing images"; continue; }
  ffmpeg -v error -y "${in[@]}" -filter_complex "${f}[v0][v1][v2][v3][v4]hstack=5" -q:v 3 "$here/look-$t.jpg"
  # PSNR of each look against off (how much it changes the picture)
  line="- $t s, PSNR against off:"
  for l in "${looks[@]:1}"; do
    n=${l%%:*}
    line="$line $n $(psnr "$(ls "$out"/off_"$t"*s.ppm | head -1)" "$(ls "$out"/"$n"_"$t"*s.ppm | head -1)" | cut -c1-5) dB,"
  done
  echo "${line%,}"
done
echo

echo "### B. Flicker (96 frames from 0:14, 1080p, lossless; PSNR between consecutive frames)"
echo
tpsnr() {  # mean PSNR between frame n and n+1 of a video
  ffmpeg -v error -i "$1" -i "$1" -lavfi "[0]format=rgb24,trim=start_frame=1,setpts=PTS-STARTPTS[a];[1]format=rgb24,trim=end_frame=95,setpts=PTS-STARTPTS[b];[a][b]psnr=stats_file=$2" -f null - 2>/dev/null
  awk '{for(i=1;i<=NF;i++) if($i ~ /^psnr_avg:/){split($i,a,":"); if(a[2]!="inf"){s+=a[2]; n++}}} END{printf "%.2f", s/n}' "$2"
}
for e in off dlss5 dlss5-natural dlss5-cinematic; do
  bench "$sintel" --upscale off --enhance $e --frames 96 --start 14 -o "$out/flicker-$e.mkv" --lossless >/dev/null
  echo "- $e: consecutive-frame PSNR $(tpsnr "$out/flicker-$e.mkv" "$out/t-$e.txt") dB"
done
# The same per shot: frames 0-47 (close-up, slow) and 48-95
echo

echo "### C. Before or after upscaling (sintel 1080p -> 3840x2160, VSR high, 240 frames from 0:14)"
echo
for place in after before auto; do
  r=$(bench "$sintel" --upscale high --enhance dlss5 --enhance-at $place --size 3840x2160 --frames 240 --start 14)
  echo "- $place ($(echo "$r" | grep -oP '^\| Enhance \| \K[^|]*')): $(echo "$r" | grep -oP '^\| Throughput \| \K[^|]*') | DLSS 5 $(echo "$r" | grep -oP '^\| DLSS 5 \(per[^|]*\| \K[^|]*')| upscale $(echo "$r" | grep -oP '^\| Upscale[^|]*\| \K[^|]*')"
  [ $place = auto ] && continue
  bench "$sintel" --upscale high --enhance dlss5 --enhance-at $place --size 3840x2160 --frames 12 --start 14.5 \
    -o "$out/place-$place.mkv" --lossless >/dev/null
  frame "$out/place-$place.mkv" 11 "$out/place-$place.png"
done
bench "$sintel" --upscale high --enhance off --size 3840x2160 --frames 12 --start 14.5 -o "$out/place-off.mkv" --lossless >/dev/null
frame "$out/place-off.mkv" 11 "$out/place-off.png"
echo "- PSNR after vs before: $(psnr "$out/place-after.png" "$out/place-before.png") dB; after vs off: $(psnr "$out/place-after.png" "$out/place-off.png") dB; before vs off: $(psnr "$out/place-before.png" "$out/place-off.png") dB"
c4="crop=1200:900:1320:360,scale=600:-1"
ffmpeg -v error -y -i "$out/place-off.png" -i "$out/place-after.png" -i "$out/place-before.png" \
  -filter_complex "[0]$c4[a];[1]$c4[b];[2]$c4[c];[a][b][c]hstack=3" -q:v 3 "$here/place-4k.jpg"
echo "- crops (off | after | before): place-4k.jpg"
echo "- 1440p output (1080p -> 2560x1440), auto:"
r=$(bench "$sintel" --upscale high --enhance dlss5 --size 2560x1440 --frames 240 --start 14)
echo "    $(echo "$r" | grep -oP '^\| Enhance \| \K[^|]*')| $(echo "$r" | grep -oP '^\| Throughput \| \K[^|]*')| DLSS 5 $(echo "$r" | grep -oP '^\| DLSS 5 \(per[^|]*\| \K[^|]*')"
