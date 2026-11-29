#!/usr/bin/env bash
# 0.7 step 2: DLSS 5 layers (Veyra-style stacking) and the per-layer controls.
#  A. Correctness (headless, sintel 1080p from 0:14, 48 frames, lossless): one default layer gives the 0.6.0 output
#     bit for bit; a skipped layer changes nothing; strength 0 gives the picture without DLSS 5; light 0 / colour 0
#     keep the brightness / the colours as they were; two runs of two layers are identical.
#  B. Cost: 1-4 layers at 1080p, two layers at 4K (after and before upscaling); GPU memory per layer.
#  C. What the model controls (tone, structure, skin) and the mix controls do: PSNR against no DLSS 5 and against
#     one default layer, plus crops of Nitid's own output (frame at 14.5 s) for the user to judge.
#  D. Flicker with two layers: PSNR between consecutive frames.
#  E. Window playback with two layers and VFX frame generation at the display refresh.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
sintel="$media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v07-02
rm -rf "$out"; mkdir -p "$out"
bench() { "$nitid_cli" bench "$@" 2>/dev/null; }
layers() { local a=(); for l in "$@"; do a+=(--enhance-layer "$l"); done; echo "${a[@]}"; }
hash() { ffmpeg -v error -i "$1" -f framemd5 - | md5sum | cut -c1-12; }
# yuv_psnr <a> <b>: "Y / U / V" PSNR in BT.709 (brightness / colour)
yuv_psnr() {
  ffmpeg -hide_banner -nostdin -i "$1" -i "$2" -lavfi \
    "[0]scale=out_color_matrix=bt709:out_range=full,format=yuv444p[a];[1]scale=out_color_matrix=bt709:out_range=full,format=yuv444p[b];[a][b]psnr" \
    -f null - 2>&1 | grep -oE 'y:[0-9.inf]+ u:[0-9.inf]+ v:[0-9.inf]+' | tail -1 | awk '{for(i=1;i<=3;i++){split($i,a,":"); printf "%s%s", (i>1?" / ":""), (a[2]=="inf"?"inf":sprintf("%.1f",a[2]))}}'
}
# run <name> <bench args...>: 48 lossless frames from 0:14 -> $out/<name>.mkv
run() { local n=$1; shift; bench "$sintel" --upscale off --frames 48 --start 14 --lossless -o "$out/$n.mkv" "$@" >"$out/$n.txt"; }

echo "### A. Correctness"
echo
run off --enhance off
run one $(layers default)
run skip $(layers default off)
run s0 $(layers strength=0)
run light0 $(layers light=0)
run colour0 $(layers colour=0)
run s2 $(layers strength=2)
run two_a $(layers default style=cinematic)
run two_b $(layers default style=cinematic)
echo "| Case | Output hash | Same as | PSNR vs off (Y / U / V, dB) |"
echo "|---|---|---|---|"
echo "| DLSS 5 off | $(hash "$out/off.mkv") | | |"
echo "| one default layer | $(hash "$out/one.mkv") | 0.6.0: 90e02bb0fbd0 → $([ "$(hash "$out/one.mkv")" = 90e02bb0fbd0 ] && echo identical || echo DIFFERENT) | $(yuv_psnr "$out/one.mkv" "$out/off.mkv") |"
echo "| default + a skipped layer | $(hash "$out/skip.mkv") | one layer → $([ "$(hash "$out/skip.mkv")" = "$(hash "$out/one.mkv")" ] && echo identical || echo DIFFERENT) | |"
echo "| strength 0 | $(hash "$out/s0.mkv") | off → $([ "$(hash "$out/s0.mkv")" = "$(hash "$out/off.mkv")" ] && echo identical || echo DIFFERENT) | $(yuv_psnr "$out/s0.mkv" "$out/off.mkv") |"
echo "| brightness change 0 | | | $(yuv_psnr "$out/light0.mkv" "$out/off.mkv") |"
echo "| colour change 0 | | | $(yuv_psnr "$out/colour0.mkv" "$out/off.mkv") |"
echo "| strength 200% | | | $(yuv_psnr "$out/s2.mkv" "$out/off.mkv") |"
echo "| two layers (default + cinematic), run 1 / 2 | $(hash "$out/two_a.mkv") / $(hash "$out/two_b.mkv") | $([ "$(hash "$out/two_a.mkv")" = "$(hash "$out/two_b.mkv")" ] && echo identical || echo DIFFERENT) | $(yuv_psnr "$out/two_a.mkv" "$out/off.mkv") |"
echo

echo "### B. Cost (240 frames from 0:14)"
echo
echo "| Layers | Size | Throughput | Round trip | GPU (all layers) | Per layer (GPU) | GPU memory while running |"
echo "|---|---|---|---|---|---|---|"
base=$(nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits | head -1)
cost() {  # cost <label> <size label> <bench args...>
  local label=$1 size=$2; shift 2
  local peak=0 r
  bench "$sintel" --frames 240 --start 14 "$@" >"$out/cost.txt" &
  local pid=$!
  while kill -0 $pid 2>/dev/null; do
    local m; m=$(nvidia-smi --query-gpu=memory.used --format=csv,noheader,nounits | head -1)
    [ "$m" -gt "$peak" ] && peak=$m
    sleep 0.2
  done
  r=$(cat "$out/cost.txt")
  echo "| $label | $size | $(grep -oP 'Throughput \| \K[0-9.]+ output fps' <<<"$r") | $(grep -oP 'round trip\) \| \K[0-9.]+ ms' <<<"$r") | $(grep -oP 'on the GPU \K[0-9.]+ ms' <<<"$r") | $(grep -oP 'model \+ mix\) \| \K[^|]+' <<<"$r" | sed 's/ $//') | +$((peak - base)) MiB |"
}
cost 0 1920x1080 --upscale off --enhance off
cost 1 1920x1080 --upscale off $(layers default)
cost 2 1920x1080 --upscale off $(layers default style=cinematic)
cost 3 1920x1080 --upscale off $(layers default style=cinematic style=natural,strength=0.5)
cost 4 1920x1080 --upscale off $(layers default style=cinematic style=natural,strength=0.5 intensity=0.5)
cost "2 (after upscaling)" "3840x2160 (VSR high)" --upscale high --size 3840x2160 --enhance-at after $(layers default style=cinematic)
cost "2 (before upscaling)" "3840x2160 (VSR high)" --upscale high --size 3840x2160 --enhance-at before $(layers default style=cinematic)
echo
echo "Memory: GPU memory in use rose by that much over the idle desktop ($base MiB) during the run (Nitid + helper)."
echo

echo "### C. What the controls do (one layer unless noted; PSNR in dB, Y / U / V)"
echo
echo "| Layer settings | vs off | vs one default layer |"
echo "|---|---|---|"
for spec in "tone=0" "tone=0.5" "structure=0" "structure=0.5" "skin=0" "skin=1" "skin=2" "structure=0,skin=0" "intensity=0.5" "strength=0.5" "light=0" "colour=0" "colour=2"; do
  n=c_${spec//[=.]/_}
  run "$n" $(layers "$spec")
  echo "| $spec | $(yuv_psnr "$out/$n.mkv" "$out/off.mkv") | $(yuv_psnr "$out/$n.mkv" "$out/one.mkv") |"
done
run c_two_def $(layers default default)
echo "| default + default (two layers) | $(yuv_psnr "$out/c_two_def.mkv" "$out/off.mkv") | $(yuv_psnr "$out/c_two_def.mkv" "$out/one.mkv") |"
echo "| default + cinematic (two layers) | $(yuv_psnr "$out/two_a.mkv" "$out/off.mkv") | $(yuv_psnr "$out/two_a.mkv" "$out/one.mkv") |"
echo
# Crops of frame 12 (14.5 s, face close-up), Nitid's own output (no desktop).
crop="crop=800:600:560:240,scale=400:-1"
strip() {  # strip <out.jpg> <names...>
  local o=$1; shift
  local in=() f="" i=0
  for n in "$@"; do in+=(-i "$out/$n.mkv"); f+="[$i]select=eq(n\,12),$crop[v$i];"; i=$((i + 1)); done
  for ((j = 0; j < i; j++)); do f+="[v$j]"; done
  ffmpeg -hide_banner -loglevel error -nostdin -y "${in[@]}" -filter_complex "${f}hstack=inputs=$i" -frames:v 1 -q:v 3 "$o"
}
strip "$here/layers-14.5.jpg" off one c_two_def two_a
strip "$here/model-14.5.jpg" one c_tone_0 c_structure_0 c_skin_0 c_skin_2
strip "$here/mix-14.5.jpg" one c_strength_0_5 c_light_0 c_colour_0 c_colour_2
echo "Crops (frame at 14.5 s): layers-14.5.jpg = off | one layer | default + default | default + cinematic;"
echo "model-14.5.jpg = one layer | tone 0 | structure 0 | skin 0 | skin 2; mix-14.5.jpg = one layer | strength 50% | brightness change 0 | colour change 0 | colour change 200%."
echo

echo "### D. Flicker (96 frames from 0:14, PSNR between consecutive frames)"
echo
flick() {  # flick <name> <args...>
  local n=$1; shift
  bench "$sintel" --upscale off --frames 96 --start 14 --lossless -o "$out/f_$n.mkv" "$@" >/dev/null
  ffmpeg -v error -i "$out/f_$n.mkv" -i "$out/f_$n.mkv" -lavfi "[0]format=rgb24,trim=start_frame=1,setpts=PTS-STARTPTS[a];[1]format=rgb24,trim=end_frame=95,setpts=PTS-STARTPTS[b];[a][b]psnr=stats_file=$out/t_$n.txt" -f null - 2>/dev/null
  awk '{for(i=1;i<=NF;i++) if($i ~ /^psnr_avg:/){split($i,a,":"); if(a[2]!="inf"){s+=a[2]; n++}}} END{printf "%.2f", s/n}' "$out/t_$n.txt"
}
echo "| off | one layer | default + default | default + cinematic |"
echo "|---|---|---|---|"
echo "| $(flick off --enhance off) | $(flick one $(layers default)) | $(flick dd $(layers default default)) | $(flick dc $(layers default style=cinematic)) |"
echo

echo "### E. Window playback (sintel 1080p from 12 s, 1920x1080 window, VFX frame gen medium at the refresh, 10 s, seek to 36 s at 4 s)"
echo
echo "| Layers | Missed refreshes | Played | DLSS 5 |"
echo "|---|---|---|---|"
log="$out/win.log"
for run_no in 1 2; do
  for L in "default" "default style=cinematic"; do
    timeout 60 "$nitid" "$sintel" --width 1920 --height 1080 --upscale off --frame-gen medium $(layers $L) --start 12 \
      --quit-after 10 --no-audio --test-seek 4:36 >"$log" 2>&1 || true
    echo "| $(wc -w <<<"$L") ($L) | $(field '[0-9]+(?= missed refreshes)') | $(field 'Played:.*?, \K[0-9]+ output frames \([0-9]+ generated\)') | $(grep -oP 'Enhance: \K.*' "$log" | tail -1) |"
  done
done

echo
echo "### F. The helper never outlives Nitid (Nitid killed while playing two layers)"
echo
hp() { ps -eo pid,cmd | grep -c '[n]itid-dlss5-helper.exe Z' || true; }
echo "| Nitid ended by | Helper processes while playing | 0.5 s after | 2 s after |"
echo "|---|---|---|---|"
for sig in KILL TERM; do
  "$nitid" "$sintel" --enhance-layer default --enhance-layer style=cinematic --start 14 --quit-after 30 --no-audio >/dev/null 2>&1 &
  pid=$!; sleep 5; before=$(hp); kill -$sig $pid; wait $pid 2>/dev/null
  sleep 0.5; a=$(hp); sleep 1.5; b=$(hp)
  echo "| SIG$sig | $before | $a | $b |"
done
