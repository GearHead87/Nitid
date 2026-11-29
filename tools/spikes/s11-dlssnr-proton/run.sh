#!/usr/bin/env bash
# S11: runs DLSS Neural Rendering on 16 Sintel frames under every Proton in the Steam folder.
#
#   tools/spikes/s11-dlssnr-proton/run.sh [proton name...]      (default: all found)
#
# Build first: tools/spikes/s11-dlssnr-proton/build.sh
# Needs nvngx_dlssnr.dll: $NITID_DLSSNR_DLL (default: the copy downloaded for this test, see NOTES.md).
# Then, under the first Proton that passed: styles 0/1/2, intensity 0.5, and 4K timing.
# Each Proton gets its own Wine prefix under ~/.cache/nitid/s11-compat/. Output: output-<date>.md here,
# frames in /tmp/s11-dlssnr/.
set -uo pipefail
root="$(cd "$(dirname "$0")/../../.." && pwd)"
here="$root/tools/spikes/s11-dlssnr-proton"
bin="$root/build-spikes/s11-dlssnr-proton"
dll="${NITID_DLSSNR_DLL:-$HOME/.local/share/nitid-untrusted/dlssnr-hf-310.8.0/nvngx_dlssnr.dll}"
steam="$HOME/.local/share/Steam"
tmp=/tmp/s11-dlssnr
day="$(date +%F)"
report="$here/output-$day.md"
w=1920 h=1080 n=16

[ -f "$bin/s11-dlssnr.exe" ] || { echo "build first: $here/build.sh"; exit 1; }
[ -f "$dll" ] || { echo "nvngx_dlssnr.dll not found: $dll"; exit 1; }
winpath() { echo "Z:$(echo "$1" | tr / '\\')"; }

mkdir -p "$tmp"
if [ ! -f "$tmp/in.rgba" ]; then
  # A close-up of a face (DLSS NR has a skin model), 16 frames from 0:14.
  ffmpeg -v error -y -ss 14 -i "$root/results/media/sintel_trailer-1080p.mp4" -frames:v $n -f rawvideo -pix_fmt rgba "$tmp/in.rgba"
fi

if [ ! -f "$tmp/in4k.rgba" ]; then
  ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s ${w}x$h -i "$tmp/in.rgba" -vf scale=3840:2160:flags=bicubic \
    -f rawvideo -pix_fmt rgba "$tmp/in4k.rgba"
fi

# run <proton dir> <out dir> <frames file> <w> <h> [style intensity]
run() {
  local p=$1 out=$2 in=$3 rw=$4 rh=$5; shift 5
  mkdir -p "$out" "$HOME/.cache/nitid/s11-compat/$(basename "$p")"
  rm -f "$out/report.txt" "$out/out.rgba"
  STEAM_COMPAT_DATA_PATH="$HOME/.cache/nitid/s11-compat/$(basename "$p")" STEAM_COMPAT_CLIENT_INSTALL_PATH="$steam" \
    timeout 600 "$p/proton" run "$bin/s11-dlssnr.exe" "$(winpath "$dll")" "$(winpath "$in")" $rw $rh $n \
    "$(winpath "$out/out.rgba")" "$(winpath "$out/report.txt")" "$@" > "$out/stdout.txt" 2> "$out/stderr.txt"
}
# png <out dir> <w> <h> <frame>
png() { ffmpeg -v error -y -f rawvideo -pix_fmt rgba -s ${2}x$3 -i "$1/out.rgba" -vf "select=eq(n\,$4)" -frames:v 1 "$1/out-$4.png"; }
section() {  # section <title> <out dir> <exit code> <seconds>
  {
    echo "## $1"
    echo
    echo "Exit code $3, $4 s."
    echo
    echo '```'
    if [ -f "$2/report.txt" ]; then tr -d '\r' < "$2/report.txt" | grep -v '^GetModule\|^hooks:'; else echo "(no report)"; tail -n 15 "$2/stderr.txt"; fi
    echo '```'
    echo
  } >> "$report"
}

protons=()
for d in "$steam"/steamapps/common/Proton* "$steam"/compatibilitytools.d/*; do
  [ -x "$d/proton" ] && protons+=("$d")
done
if [ $# -gt 0 ]; then
  sel=(); for p in "${protons[@]}"; do for want in "$@"; do [ "$(basename "$p")" = "$want" ] && sel+=("$p"); done; done
  protons=("${sel[@]}")
fi

{
  echo "# S11 output ($day)"
  echo
  echo "- DLL: \`$(basename "$dll")\` sha256 \`$(sha256sum "$dll" | cut -c1-16)…\`"
  echo "- Driver: $(cat /sys/module/nvidia/version 2>/dev/null)"
  echo "- Input: Sintel trailer 0:14, $n frames ${w}x${h} (4K: the same frames scaled up bicubic)"
  echo
} > "$report"

passed=
for p in "${protons[@]}"; do
  name="$(basename "$p")"
  echo "== $name"
  out="$tmp/$name"
  start=$SECONDS
  run "$p" "$out" "$tmp/in.rgba" $w $h
  code=$?
  section "$name ($(cut -d' ' -f2 "$p/version" 2>/dev/null))" "$out" $code $((SECONDS - start))
  if grep -q "RESULT: PASS" "$out/report.txt" 2>/dev/null; then
    png "$out" $w $h 0; png "$out" $w $h $((n - 1))
    [ -n "$passed" ] || passed=$p
  fi
  grep -E "RESULT|median|CreateFeature" "$out/report.txt" 2>/dev/null | tr -d '\r'
done

if [ -n "$passed" ]; then
  pname="$(basename "$passed")"
  for v in "1 1.0" "2 1.0" "0 0.5"; do
    set -- $v
    out="$tmp/style$1-int$2"
    echo "== $pname, style $1, intensity $2"
    start=$SECONDS
    run "$passed" "$out" "$tmp/in.rgba" $w $h $1 $2 0
    code=$?
    section "$pname: style $1, intensity $2" "$out" $code $((SECONDS - start))
    png "$out" $w $h $((n - 1))
    grep -E "RESULT|median" "$out/report.txt" 2>/dev/null | tr -d '\r'
  done
  out="$tmp/4k"
  echo "== $pname, 4K"
  start=$SECONDS
  run "$passed" "$out" "$tmp/in4k.rgba" 3840 2160
  code=$?
  section "$pname: 3840x2160" "$out" $code $((SECONDS - start))
  grep -E "RESULT|median" "$out/report.txt" 2>/dev/null | tr -d '\r'
fi
echo "report: $report"
