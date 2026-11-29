#!/usr/bin/env bash
# 0.8 step 1: picture adjustments (sharpening, FXAA, colour, 3D LUT) after upscaling / DLSS 5, before frame gen.
#  A. Nothing changes at the defaults; an identity LUT changes nothing.
#  B. Each control moves the right statistic (stats.py: mean luma, contrast = luma std dev, saturation, warmth =
#     mean R - B, detail = mean |Laplacian|), sintel 1080p frame at 38.5 s (desert: mid-tones).
#  C. FXAA on a synthetic aliased edge (black / white, a shallow slope): share of in-between pixels, and on sintel.
#  D. Cost (1080p, 4K) of everything at once; with frame generation (generated frames carry the adjustments).
#  E. Crops of Nitid's output for the user to judge.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
sintel="$media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v08-01
rm -rf "$out"; mkdir -p "$out"
bench() { "$nitid_cli" bench "$@" 2>/dev/null; }
hash() { ffmpeg -v error -i "$1" -f framemd5 - | md5sum | cut -c1-12; }
st() { "$here/stats.py" "$1" "${2:-12}"; }
run() { local n=$1; shift; bench "$sintel" --upscale off --frame-gen off --frames 24 --start 38 --lossless -o "$out/$n.mkv" "$@" >"$out/$n.txt"; }

# An identity LUT (33^3) and a "warm film" test LUT (lifts reds, lowers blues, slight S-curve).
python3 - "$out" <<'PY'
import sys
n = 33
for name, f in (("identity", lambda r, g, b: (r, g, b)),
                ("warm", lambda r, g, b: (min(1, r * 1.08 + 0.02), g, max(0, b * 0.88)))):
    with open(f"{sys.argv[1]}/{name}.cube", "w") as o:
        o.write(f'TITLE "{name}"\nLUT_3D_SIZE {n}\n')
        for bi in range(n):
            for gi in range(n):
                for ri in range(n):
                    r, g, b = f(ri / (n - 1), gi / (n - 1), bi / (n - 1))
                    o.write(f"{r:.6f} {g:.6f} {b:.6f}\n")
PY

echo "### A. Defaults change nothing"
echo
run off
run def --adjust default
run ident --lut "$out/identity.cube"
echo "| Case | Hash | |"
echo "|---|---|---|"
echo "| no adjustments | $(hash "$out/off.mkv") | |"
echo "| --adjust default | $(hash "$out/def.mkv") | $([ "$(hash "$out/def.mkv")" = "$(hash "$out/off.mkv")" ] && echo "identical" || echo DIFFERENT) |"
echo "| identity LUT (33^3) | $(hash "$out/ident.mkv") | PSNR vs none $(psnr "$out/ident.mkv" "$out/off.mkv") dB, $(grep -oP 'Picture \| \K[^|]+' "$out/ident.txt") |"
echo

echo "### B. What each control does (frame at 38.5 s, desert)"
echo
echo "| Setting | mean luma | contrast (luma SD) | saturation | warmth (R-B) | detail | PSNR vs none |"
echo "|---|---|---|---|---|---|---|"
row() { local n=$1 label=$2; read -r m sd sa wa de _ <<<"$(st "$out/$n.mkv")"; echo "| $label | $m | $sd | $sa | $wa | $de | $( [ "$n" = off ] && echo - || psnr "$out/$n.mkv" "$out/off.mkv") |"; }
row off "none"
for spec in brightness=0.1 brightness=-0.1 contrast=1.3 contrast=0.7 saturation=1.5 saturation=0 gamma=1.5 gamma=0.7 \
            temperature=0.5 temperature=-0.5 sharpen=0.5 sharpen=1 aa=fxaa; do
  n=b_${spec//[=.-]/_}
  run "$n" --adjust "$spec"
  row "$n" "$spec"
done
run b_warm --lut "$out/warm.cube"
row b_warm "LUT warm (test LUT: R x1.08, B x0.88)"
run b_warm50 --lut "$out/warm.cube" --adjust lut-strength=0.5
row b_warm50 "LUT warm at 50%"
echo

echo "### C. FXAA on an aliased edge"
echo
# 1920x1080, white above a line of slope 0.1 (jagged steps), black below; lossless.
ffmpeg -v error -y -f lavfi -i "color=black:s=1920x1080:d=1:r=24,format=gray,geq=lum='if(gt(Y\,540+(X-960)*0.1)\,0\,255)'" \
  -c:v ffv1 -pix_fmt yuv444p "$out/edge.mkv"
bench "$out/edge.mkv" --upscale off --frame-gen off --frames 4 --lossless -o "$out/edge_off.mkv" >/dev/null
bench "$out/edge.mkv" --upscale off --frame-gen off --frames 4 --lossless -o "$out/edge_fxaa.mkv" --adjust aa=fxaa >/dev/null
echo "| | in-between pixels (share of the frame) |"
echo "|---|---|"
echo "| off | $(st "$out/edge_off.mkv" 1 | awk '{print $6}') |"
echo "| FXAA | $(st "$out/edge_fxaa.mkv" 1 | awk '{print $6}') |"
ffmpeg -v error -y -i "$out/edge_off.mkv" -i "$out/edge_fxaa.mkv" -filter_complex \
  "[0]select=eq(n\,1),crop=96:48:912:516,scale=384:192:flags=neighbor[a];[1]select=eq(n\,1),crop=96:48:912:516,scale=384:192:flags=neighbor[b];[a][b]hstack" \
  -frames:v 1 "$here/fxaa-edge.png"
echo
echo "Crop (4x, nearest): fxaa-edge.png = off | FXAA"
echo

echo "### D. Cost (240 frames from 0:14)"
echo
all="aa=fxaa,sharpen=0.4,contrast=1.1,saturation=1.1,temperature=0.2"
echo "| Size | Adjustments | Throughput | Picture per source frame |"
echo "|---|---|---|---|"
for c in "1920x1080|off|" "1920x1080|$all + LUT|1" "3840x2160 (VSR high)|off|" "3840x2160 (VSR high)|$all + LUT|1"; do
  IFS='|' read -r size label on <<<"$c"
  args=(--frame-gen off --frames 240 --start 14)
  [[ $size == 3840* ]] && args+=(--upscale high --size 3840x2160) || args+=(--upscale off)
  [ -n "$on" ] && args+=(--adjust "$all" --lut "$out/warm.cube")
  r=$(bench "$sintel" "${args[@]}")
  echo "| $size | $label | $(grep -oP 'Throughput \| \K[0-9.]+ output fps' <<<"$r") | $(grep -oP 'Picture \| .*\(\K[0-9.]+ ms' <<<"$r" || echo -) |"
done
# With frame generation: generated frames are made from adjusted frames (saturation 0 -> every frame grey).
bench "$sintel" --upscale off --frame-gen medium --multiplier 2 --frames 48 --start 14 --lossless -o "$out/fg_grey.mkv" --adjust saturation=0 >/dev/null
echo
echo "With VFX frame generation 2x and saturation 0: mean saturation of a generated frame (index 1): $(st "$out/fg_grey.mkv" 1 | awk '{print $3}'), of a real frame (index 2): $(st "$out/fg_grey.mkv" 2 | awk '{print $3}')"
echo

echo "### E. Crops (frame at 38.5 s): picture-38.5.jpg"
crop="crop=800:600:560:240,scale=320:-1"
names=(off b_contrast_1_3 b_saturation_1_5 b_temperature_0_5 b_sharpen_1 b_warm)
in=(); f=""; i=0
for n in "${names[@]}"; do in+=(-i "$out/$n.mkv"); f+="[$i]select=eq(n\,12),$crop[v$i];"; i=$((i + 1)); done
for ((j = 0; j < i; j++)); do f+="[v$j]"; done
ffmpeg -hide_banner -loglevel error -nostdin -y "${in[@]}" -filter_complex "${f}hstack=inputs=$i" -frames:v 1 -q:v 3 "$here/picture-38.5.jpg"
echo "none | contrast 130% | saturation 150% | temperature +50% | sharpen 100% | warm test LUT"
