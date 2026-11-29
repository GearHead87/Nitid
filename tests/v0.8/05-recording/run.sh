#!/usr/bin/env bash
# 0.8 step 5: recording in the player (F9 / Rec / --record): the enhanced picture (not the controls), NVENC, the
# file's sound copied in sync; the recording's time is the video's (pause pauses it), a seek ends it.
#  A. Recording while playing (sintel from 14 s, 1920x1080 window, 8 s): with VFX frame gen per refresh (165 fps) and
#     without (24 fps): frames, frame steps, sound offset against the source; missed refreshes vs not recording.
#  B. A pause in the middle (2 s): the recording leaves it out, the sound stays in sync.
#  C. A seek while recording: the recording ends at the seek, the file is complete.
#  D. F9 starts and stops (into --record-dir, a file name with the date).
#  E. DLSS 5 + recording.
#  F. Live input (a synthetic test pattern on PipeWire, nothing from the desktop): video only.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
source "$(dirname "$0")/../../v0.4/common.sh" 2>/dev/null || true
here="$(cd "$(dirname "$0")" && pwd)"
out=/tmp/nitid-v08-05
rm -rf "$out"; mkdir -p "$out"
sintel="$media/sintel_trailer-1080p.mp4"
run() { timeout 90 "$nitid" "$sintel" --width 1920 --height 1080 --start 14 --volume 0.2 "$@" 2>&1; }
num() { grep -oP "$1" <<<"$log" | tail -1; }
steps() {  # most common frame steps (ms): "6:918 7:59 ..."
  ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$1" | sort -g |
    awk 'NR>1{d=sprintf("%.0f",($1-p)*1000); s[d]++} {p=$1} END{for(k in s) print k":"s[k]}' | sort -t: -k2 -nr | head -3 | paste -sd' '
}
vinfo() { ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=codec_name,width,height,nb_read_packets -of csv=p=0 "$1"; }
dur() { ffprobe -v error -show_entries format=duration -of csv=p=0 "$1"; }
audio_from() { grep -oP 'copied \([a-z0-9]+, from \K[0-9.]+' <<<"$log" | head -1; }

echo "### A. Recording while playing (8 s)"
echo
echo "| Frame gen | Recording | Missed refreshes | File: codec, size, frames | Duration | Frame steps (ms:count) | Sound offset vs source (ms), correlation |"
echo "|---|---|---|---|---|---|---|"
for fg in medium off; do
  for rec in no yes no yes; do
    f="$out/a_$fg.mkv"
    args=(--frame-gen $fg --quit-after 8); [ $rec = yes ] && args+=(--record "$f")
    log=$(run "${args[@]}")
    if [ $rec = yes ]; then
      echo "| $fg | yes | $(num '[0-9]+(?= missed refreshes)') | $(vinfo "$f") | $(dur "$f") | $(steps "$f") | $("$here/../04-export/av_offset.py" "$f" "$sintel" "$(audio_from)" 6) |"
    else
      echo "| $fg | no | $(num '[0-9]+(?= missed refreshes)') | | | | |"
    fi
  done
done
echo

echo "### B. A 2 s pause at 3 s while recording (10 s run)"
echo
log=$(run --frame-gen off --quit-after 10 --test-pause 3:2 --record "$out/b.mkv")
echo "- recorded: $(vinfo "$out/b.mkv"), duration $(dur "$out/b.mkv") s (played: 10 s - 2 s paused = about 8 s)"
echo "- largest frame step: $(ffprobe -v error -select_streams v:0 -show_entries packet=pts_time -of csv=p=0 "$out/b.mkv" | sort -g | awk 'NR>1{d=$1-p; if(d>m)m=d} {p=$1} END{printf "%.0f ms", m*1000}') (no 2 s gap)"
echo "- sound offset vs source from $(audio_from) s: $("$here/../04-export/av_offset.py" "$out/b.mkv" "$sintel" "$(audio_from)" 7) (ms, correlation)"
echo

echo "### C. A seek while recording (to 40 s at 4 s)"
echo
log=$(run --frame-gen off --quit-after 7 --test-seek 4:40 --record "$out/c.mkv")
echo '```'
grep -E 'Recording ended|recording ended' <<<"$log" | head -2
echo '```'
echo "- file: $(vinfo "$out/c.mkv"), duration $(dur "$out/c.mkv") s, decode errors $(ffmpeg -v error -i "$out/c.mkv" -f null - 2>&1 | wc -l)"
echo

echo "### D. F9 at 2 s and 5 s"
echo
mkdir -p "$out/recs"
log=$(run --frame-gen off --quit-after 7 --record-dir "$out/recs" --test-key 2:F9 --test-key 5:F9)
echo '```'
grep -E '^Recording (to|saved)' <<<"$log" | sed "s|$out|\$OUT|g"
echo '```'
f=$(ls "$out"/recs/*.mkv 2>/dev/null | head -1)
[ -n "$f" ] && echo "- $(basename "$f"): $(vinfo "$f"), duration $(dur "$f") s"
echo

echo "### E. DLSS 5 + VFX frame gen + recording (8 s, two runs each)"
echo
echo "| Recording | Missed refreshes | DLSS 5 | File frames |"
echo "|---|---|---|---|"
for rec in no yes no yes; do
  args=(--frame-gen medium --enhance dlss5 --quit-after 8); [ $rec = yes ] && args+=(--record "$out/e.mkv")
  log=$(run "${args[@]}")
  echo "| $rec | $(num '[0-9]+(?= missed refreshes)') | $(grep -oP '^Enhance:\s+\K.*' <<<"$log" | head -1) | $([ $rec = yes ] && vinfo "$out/e.mkv" | cut -d, -f4) |"
done
echo

echo "### F. Live input (synthetic 1280x720 60 fps test pattern on PipeWire), recording 6 s"
echo
if declare -f gst_source >/dev/null && command -v gst-launch-1.0 >/dev/null; then
  gst_source nitid-rec-test 20 ball 1280x720 60
  log=$(timeout 40 "$nitid" --pipewire nitid-rec-test --quit-after 6 --record "$out/f.mkv" 2>&1)
  echo "- $(grep -oP '^Live:.*' <<<"$log" | cut -c1-90)"
  echo "- file: $(vinfo "$out/f.mkv"), duration $(dur "$out/f.mkv") s, sound streams: $(ffprobe -v error -select_streams a -show_entries stream=index -of csv=p=0 "$out/f.mkv" | wc -l), steps $(steps "$out/f.mkv")"
else
  echo "(no GStreamer PipeWire source)"
fi
