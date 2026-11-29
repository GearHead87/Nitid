#!/usr/bin/env bash
# 0.8 step 4: nitid-cli export (NVENC through FFmpeg, CUDA frames, the source's sound copied).
#  A. Picture: export vs a lossless render of the same frames (bench --lossless): PSNR and colour shift.
#  B. Sound: the exported sound against the source's from the same point (cross-correlation offset), durations.
#  C. Containers and codecs: mkv / mp4 / mov x hevc / h264 / av1: frames, rate, size, decodes cleanly.
#  D. Speed: 1080p, frame generation 2x (48 fps), 4K (VSR high), DLSS 5, picture adjustments, a preset.
#  E. Errors and edge cases: unknown container, PCM sound into MP4 (FFmpeg 9.1 takes it), --no-audio.
#  F. The release tarball built in Docker (its own FFmpeg 9.1 with NVENC): export works.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
out=/tmp/nitid-v08-04
rm -rf "$out"; mkdir -p "$out"
sintel="$media/sintel_trailer-1080p.mp4"
ex() { "$nitid_cli" export "$@" -q 2>/dev/null; }
probe() {  # probe <file>: "codec WxH fps frames duration audio"
  local v a
  v=$(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=codec_name,width,height,avg_frame_rate,nb_read_packets -of csv=p=0 "$1")
  a=$(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name -of csv=p=0 "$1")
  echo "$v,$(ffprobe -v error -show_entries format=duration -of csv=p=0 "$1"),${a:-none}"
}
decodes() { ffmpeg -v error -i "$1" -f null - 2>&1 | wc -l; }

echo "### A. Picture (sintel 1080p from 14 s, 4 s, no upscaling, HEVC quality 18 / 23 / 30)"
echo
"$nitid_cli" bench "$sintel" --upscale off --start 14 --frames 96 --lossless -o "$out/ref.mkv" >/dev/null 2>&1
echo "| Quality | Size | PSNR vs lossless (Y / U / V) | Mean R / G / B difference |"
echo "|---|---|---|---|"
for q in 18 23 30; do
  ex "$sintel" -o "$out/q$q.mkv" --upscale off --start 14 --frames 96 --quality $q >/dev/null
  p=$(ffmpeg -hide_banner -nostdin -i "$out/q$q.mkv" -i "$out/ref.mkv" -lavfi "[0]format=yuv444p[a];[1]scale=out_color_matrix=bt709:out_range=tv,format=yuv444p[b];[a][b]psnr" -f null - 2>&1 | grep -oE 'y:[0-9.]+ u:[0-9.]+ v:[0-9.]+' | tail -1)
  d=$(python3 - "$out/q$q.mkv" "$out/ref.mkv" <<'PY'
import subprocess, sys
import numpy as np
def frames(p):
    r = subprocess.run(["ffmpeg","-v","error","-i",p,"-frames:v","96","-f","rawvideo","-pix_fmt","rgb24","-"],capture_output=True,check=True).stdout
    return np.frombuffer(r,np.uint8).reshape(-1,1080,1920,3).astype(np.float64)
a,b=frames(sys.argv[1]),frames(sys.argv[2]); n=min(len(a),len(b))
d=(a[:n]-b[:n]).mean(axis=(0,1,2)); print(" / ".join(f"{x:+.2f}" for x in d))
PY
)
  echo "| $q | $(du -k "$out/q$q.mkv" | cut -f1) KB | $p | $d |"
done
echo

echo "### B. Sound (export from 14 s and from 31.5 s, 8 s each)"
echo
echo "| From | Video duration | Audio packets end | Offset vs source (ms) | Correlation |"
echo "|---|---|---|---|---|"
for st in 14 31.5; do
  ex "$sintel" -o "$out/s$st.mkv" --upscale off --start $st --duration 8 >/dev/null
  vd=$(ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$out/s$st.mkv" | sort -g | tail -1)
  ad=$(ffprobe -v error -select_streams a:0 -show_entries packet=pts_time,duration_time -of csv=p=0 "$out/s$st.mkv" | awk -F, '{e=$1+$2; if(e>m)m=e} END{print m}')
  echo "| $st s | $(python3 -c "print(f'{$vd + 1/24:.3f}')") s | $ad s | $("$here/av_offset.py" "$out/s$st.mkv" "$sintel" $st 7 | tr ' ' '|' | sed 's/|/ | /') |"
done
echo

echo "### C. Containers and codecs (2 s from 20 s)"
echo
echo "| File | codec, size, rate, frames, duration, sound | Decode errors |"
echo "|---|---|---|"
for c in "mkv hevc" "mp4 hevc" "mov hevc" "mkv h264" "mp4 h264" "mkv av1" "mp4 av1"; do
  read -r ext codec <<<"$c"
  f="$out/c_$codec.$ext"
  ex "$sintel" -o "$f" --upscale off --start 20 --duration 2 --codec $codec >/dev/null
  echo "| $codec .$ext | $(probe "$f") | $(decodes "$f") |"
done
echo

echo "### D. Speed (sintel from 14 s, 10 s of video)"
echo
"$nitid_cli" presets save "Export test" --upscale off --frame-gen high --multiplier 2 --adjust contrast=1.1,sharpen=0.3 >/dev/null 2>&1
echo "| Job | Output | Frames | Time | Real time | Size |"
echo "|---|---|---|---|---|---|"
job() {  # job <label> <args...>
  local label=$1; shift
  local r; r=$("$nitid_cli" export "$sintel" -o "$out/d.mkv" --start 14 --duration 10 -q "$@" 2>/dev/null)
  echo "| $label | $(grep -oP 'Output .*: \K.*(?=, quality| , )' <<<"$r" | head -1) | $(grep -oP 'Video \| \K[0-9]+' <<<"$r") | $(grep -oP 'Time \| \K[0-9.]+ s' <<<"$r") | $(grep -oP '\(\K[0-9.]+x(?= real time\) \|$)' <<<"$r") | $(grep -oP 'File \| .*?\(\K[0-9.]+ MB' <<<"$r") |"
}
job "1080p, no upscaling" --upscale off
job "frame gen VFX high 2x" --upscale off --frame-gen high --multiplier 2
job "4K (VSR high)" --size 3840x2160
job "4K (VSR high) + VFX 2x" --size 3840x2160 --frame-gen medium --multiplier 2
job "1080p + DLSS 5" --upscale off --enhance dlss5
job "1080p + picture adjustments + LUT" --upscale off --adjust aa=fxaa,sharpen=0.4,contrast=1.1 --lut "$out/../nitid-v08-01/warm.cube"
job "--preset \"Export test\"" --preset "Export test"
"$nitid_cli" presets delete "Export test" >/dev/null 2>&1
echo

echo "### E. Errors"
echo
echo '```'
"$nitid_cli" export "$sintel" -o "$out/x.xyz" --frames 10 2>&1 | tail -1; echo "exit $?"
ffmpeg -v error -y -f lavfi -i "testsrc2=s=1280x720:r=30:d=3" -f lavfi -i "sine=f=440:d=3" -c:v libx264 -c:a pcm_s16le "$out/pcm.mkv"
"$nitid_cli" export "$out/pcm.mkv" -o "$out/pcm.mp4" --upscale off -q 2>&1 | grep -E 'Sound'; echo "  -> $(probe "$out/pcm.mp4"), decode errors $(decodes "$out/pcm.mp4")"
"$nitid_cli" export "$out/pcm.mkv" -o "$out/pcm_ok.mkv" --upscale off -q 2>&1 | grep -E 'Sound'
"$nitid_cli" export "$out/pcm.mkv" -o "$out/pcm_noaudio.mp4" --upscale off --no-audio -q 2>&1 | grep -E 'Sound'
echo '```'
echo

echo "### F. The release tarball (Docker build, bundled FFmpeg)"
echo
tb=$(ls /tmp/nitid-docker-out/nitid-*-linux-x86_64.tar.gz 2>/dev/null | tail -1)
if [ -n "$tb" ]; then
  rm -rf "$out/rel"; mkdir -p "$out/rel"; tar -xzf "$tb" -C "$out/rel"; app=$(ls -d "$out"/rel/nitid-*)
  echo '```'
  ldd "$app/lib/libavcodec.so"* | grep -c 'not found' | sed 's/^/libavcodec: missing libraries: /'
  env -u LD_LIBRARY_PATH "$app/bin/nitid-cli" export "$sintel" -o "$out/rel.mp4" --upscale off --start 14 --duration 4 -q 2>&1 | grep -E 'File|Video|Sound'
  echo "$(probe "$out/rel.mp4"), decode errors: $(decodes "$out/rel.mp4")"
  echo '```'
else
  echo "(no Docker build in /tmp/nitid-docker-out)"
fi
