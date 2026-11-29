#!/usr/bin/env bash
# 0.6 step 1: DLSS 5 (DLSS Neural Rendering) built into Nitid, through the helper under Proton.
#  A. nitid-cli info: DLSS 5 available, which Proton, all Protons found.
#  B. Missing pieces are reported, not fatal: no DLL, unknown Proton, no helper. Playback continues without DLSS 5.
#  C. Headless (nitid-cli bench): helper start time (cold: new Proton prefix; warm), DLSS 5 cost at 1080p and 4K, output
#     deterministic (two runs identical) and changed vs DLSS 5 off; another Proton.
#  D. Window playback (sintel 1080p in a 1920x1080 window, 8 s): DLSS 5 on from the start, then toggled with E;
#     missed refreshes, helper start, no leftovers after quitting (helper processes, /dev/shm files).
set -uo pipefail
source "$(dirname "$0")/../common.sh"
sintel="$media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v06-01
mkdir -p "$out"
bench() { "$nitid_cli" bench "$@" 2>/dev/null; }
row() { grep -E "$1" | head -1 | sed 's/^/    /'; }

echo "### A. nitid-cli info"
echo; echo '```'; "$nitid_cli" info 2>/dev/null | grep -E '^(GPU|DLSS 5|Protons)'; echo '```'; echo

echo "### B. Missing pieces"
echo
echo "- No DLL: \`$(NITID_DLSS5_DLL=/nonexistent/nvngx_dlssnr.dll "$nitid_cli" info 2>/dev/null | grep '^DLSS 5')\`"
echo "- Unknown Proton: \`$(NITID_PROTON=Proton-9000 "$nitid_cli" info 2>/dev/null | grep '^DLSS 5')\`"
E=$(mktemp -d)
echo "- No helper: \`$(NITID_DLSS5_HELPER_DIR=$E "$nitid_cli" info 2>/dev/null | grep '^DLSS 5')\`"
rmdir "$E"
echo "- Bench with --enhance dlss5 but no DLL:"
NITID_DLSS5_DLL=/nonexistent/x.dll bench "$sintel" --upscale off --enhance dlss5 --frames 48 --start 14 | row '^\| Enhance|^DLSS 5'
NITID_DLSS5_DLL=/nonexistent/x.dll bench "$sintel" --upscale off --enhance dlss5 --frames 48 --start 14 | row '^\| Output frames'
echo

echo "### C. Headless"
echo
cache="${XDG_CACHE_HOME:-$HOME/.cache}/nitid/dlss5"
cold=$(mktemp -d)
echo "- Cold start (empty cache: Proton creates its prefix), GE-Proton11-12:"
XDG_CACHE_HOME=$cold bench "$sintel" --upscale off --enhance dlss5 --frames 24 --start 14 | row '^DLSS 5'
rm -rf "$cold"
for i in 1 2; do
  echo "- Warm start $i:"
  bench "$sintel" --upscale off --enhance dlss5 --frames 24 --start 14 | row '^DLSS 5'
done
for size in 1920x1080 3840x2160; do
  for e in off dlss5; do
    echo "- $size, enhance $e (240 frames from 0:14, no upscaling at 1080p / VSR high to 4K):"
    up=off; [ $size = 3840x2160 ] && up=high
    r=$(bench "$sintel" --upscale $up --enhance $e --size $size --frames 240 --start 14)
    echo "$r" | row '^\| Throughput'
    echo "$r" | row '^\| DLSS 5 \(per'
    echo "$r" | row '^\| Upscale'
  done
done
echo "- Output (1080p, 48 frames, lossless):"
bench "$sintel" --upscale off --enhance off --frames 48 --start 14 -o "$out/off.mkv" --lossless >/dev/null
bench "$sintel" --upscale off --enhance dlss5 --frames 48 --start 14 -o "$out/a.mkv" --lossless >/dev/null
bench "$sintel" --upscale off --enhance dlss5 --frames 48 --start 14 -o "$out/b.mkv" --lossless >/dev/null
ha=$(ffmpeg -v error -i "$out/a.mkv" -f framemd5 - | md5sum | cut -c1-12)
hb=$(ffmpeg -v error -i "$out/b.mkv" -f framemd5 - | md5sum | cut -c1-12)
echo "    two DLSS 5 runs: $ha / $hb ($([ "$ha" = "$hb" ] && echo identical || echo DIFFERENT))"
echo "    PSNR DLSS 5 vs off: $(psnr "$out/a.mkv" "$out/off.mkv") dB (lower = more changed)"
echo "- Another Proton (Proton 11.0):"
bench "$sintel" --upscale off --enhance dlss5 --frames 48 --start 14 --proton "Proton 11.0" | row '^DLSS 5'
echo

echo "### D. Window playback (sintel 1080p, 1920x1080 window, VSR off, VFX frame gen off)"
echo
before_p=$(helper_procs) before_s=$(shm_files)
for e in off dlss5 off dlss5 off dlss5; do
  play 8 "$sintel" --start 14 --width 1920 --height 1080 --upscale off --frame-gen off --enhance $e --no-audio >/dev/null
  echo "- enhance $e: $(grep -E '^Display:' "$log" | sed 's/^Display: *//')"
  [ $e = dlss5 ] && echo "    $(grep -m1 'DLSS 5: ready' "$log" | sed 's/^.*DLSS 5: /DLSS 5: /') | $(grep -E '^Enhance' "$log" | tail -1 | sed 's/^Enhance: *//')"
done
sleep 3
echo "    after quitting: helper processes $(helper_procs) (before: $before_p), /dev/shm files $(shm_files) (before: $before_s)"
play 8 "$sintel" --start 14 --width 1920 --height 1080 --upscale off --frame-gen off --no-audio \
  --test-key 2:E --test-key 5:E >/dev/null
echo "- Toggled with E at 2 s (on) and 5 s (off):"
echo "    $(grep -c 'DLSS 5: ready' "$log") helper start(s), $(grep -c 'DLSS 5: off, stopping' "$log") stop(s)"
echo "    $(grep -E '^Display:' "$log")"
sleep 3
echo "    after quitting: helper processes $(helper_procs), /dev/shm files $(shm_files)"
