#!/usr/bin/env bash
# 0.11 step 1: subtitles in nitid and nitid-qt. Window captures (Nitid's own window image), no desktop.
#
#   tests/v0.11/01-subtitles/run.sh [build dir]       (media: tests/v0.11/make-media.sh first)
#
# Pictures: frame generation and upscaling off (the same frame at the same time in every run), 1280x720 window;
# "diff" = where a capture differs from the same moment without subtitles (= the subtitles), as box and pixel count.
#  A. Timing (external SRT): lines at 1-4, 5-8, 9-12 (two rows), 14-18 s.
#  B. Delay +1000 ms.          C. The MKV's tracks: SRT, ASS (own styles + a sign at the top), PGS, forced SRT.
#  D. Which track opens (languages, default, forced, --sub-track, auto-loaded file).
#  E. Text encodings: UTF-16, Windows-1252, Windows-1256 (auto and chosen), a broken file.
#  F. Style: size, colour, box, height, black bars, the file's ASS style vs mine.
#  G. Seek.   H. With upscaling + frame generation (default settings): sharp on every frame.
#  I. nitid-qt draws the same (bit for bit).   J. Keys J / Y / = and subtitles.conf.
#  K. Recording with burn-in, and nitid-cli export --sub.   L. Pacing with subtitles on.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
build=$(realpath "${1:-$root/build}")
nitid="$build/apps/nitid/nitid"; qt="$build/apps/nitid-qt/nitid-qt"; cli="$build/apps/nitid-cli/nitid-cli"
media="$root/results/media"; subs="$media/subtitle-tests"; mkv="$subs/sintel_subs.mkv"; sintel="$media/sintel_trailer-1080p.mp4"
out=/tmp/nitid-v011-01
rm -rf "$out"; mkdir -p "$out/cfg"
export XDG_CONFIG_HOME="$out/cfg"
cd /tmp
img() { "$here/img.py" "$@"; }
fixed=(--width 1280 --height 720 --no-audio --frame-gen off --upscale off)
# cap <tag> <app> <video> <times...> -- <options...>: window captures <out>/<tag>_<t>s.ppm, log <out>/<tag>.log
cap() {
  local tag=$1 app=$2 video=$3; shift 3
  local times=()
  while [ $# -gt 0 ] && [ "$1" != "--" ]; do times+=("$1"); shift; done
  shift
  timeout 90 "$app" "$video" "${fixed[@]}" --capture-at "${times[@]}" --capture-prefix "$out/$tag" "$@" > "$out/$tag.log" 2>&1
}
ref() { echo "$out/ref_$1.ppm"; }  # the same moment, no subtitles
row() {  # row <tag> <time> <label>
  printf "| %s | %s | %s |\n" "$3" "$2 s" "$(img diff "$out/$1_$2s.ppm" "$out/ref_$2s.ppm")"
}

echo "nitid $("$nitid" --version), nitid-qt $("$qt" --version); libass $(pkg-config --modversion libass 2>/dev/null)"
echo
times=(0.50 2.00 4.50 6.00 10.00 13.00)
cap ref "$nitid" "$sintel" 0.5 1.5 2.0 2.5 4.5 6.0 10.0 13.0 -- --sub-track off
cap refmkv "$nitid" "$mkv" 3.0 6.0 10.0 -- --sub-track off
for t in 3.00 6.00 10.00; do cp "$out/refmkv_${t}s.ppm" "$out/refm_${t}s.ppm"; done

echo "### A. Timing (external UTF-8 SRT)"
echo
cap a "$nitid" "$sintel" 0.5 2.0 4.5 6.0 10.0 13.0 -- --sub "$subs/ext/utf8.srt"
echo "| Line | Time | Subtitles drawn (difference from no subtitles) |"
echo "|---|---|---|"
for t in "${times[@]}"; do
  case $t in 2.00) l="one (1-4 s)";; 6.00) l="two (5-8 s, italics)";; 10.00) l="three (9-12 s, two rows)";; *) l="(none)";; esac
  row a $t "$l"
done
echo

echo "### B. Delay +1000 ms (line one: 2-5 s)"
echo
cap b "$nitid" "$sintel" 1.5 2.5 4.5 -- --sub "$subs/ext/utf8.srt" --sub-delay 1000
echo "| Expect | Time | Drawn |"; echo "|---|---|---|"
row b 1.50 "nothing"; row b 2.50 "line one"; row b 4.50 "line one"
echo

echo "### C. The MKV's tracks"
echo
echo "| Track | Time | Drawn |"; echo "|---|---|---|"
cap c1 "$nitid" "$mkv" 6.0 -- --sub-track 1
cap c2 "$nitid" "$mkv" 6.0 -- --sub-track 2
cap c3 "$nitid" "$mkv" 10.0 -- --sub-track 3
cap c4 "$nitid" "$mkv" 3.0 -- --sub-track 4
for x in "c1 6.00 1 English SRT" "c2 6.00 2 French ASS (bottom line + sign at the top)" "c3 10.00 3 PGS box (canvas 980x90 at y 930)" "c4 3.00 4 Japanese forced"; do
  set -- $x; tag=$1 t=$2; shift 2
  printf "| %s | %s | %s |\n" "$*" "$t s" "$(img diff "$out/${tag}_${t}s.ppm" "$out/refm_${t}s.ppm")"
done
echo
echo "Track list (nitid's terminal):"
echo '```'
grep -E '^Subtitles: [0-9]|^  [ *][0-9]' "$out/c1.log"
echo '```'
echo

echo "### D. Which track opens"
echo
echo "| Options | Shown |"; echo "|---|---|"
d() {  # d <tag> <label> <options...>
  local tag=$1 label=$2; shift 2
  timeout 40 "$nitid" "$mkv" "${fixed[@]}" --quit-after 1.5 "$@" > "$out/$tag.log" 2>&1
  printf "| %s | %s |\n" "$label" "$(grep -E '^Subtitles( off|: [A-Za-z])' "$out/$tag.log" | head -1 | sed 's/^Subtitles: //')"
}
d d1 "(no languages)" 
d d2 "--sub-lang fr" --sub-lang fr
d d3 "--sub-lang de,en" --sub-lang de,en
d d4 "--sub-track off" --sub-track off
d d5 "--sub-track 5 (the auto-loaded sintel_subs.en.srt)" --sub-track 5
d d6 "--sub-track ja" --sub-track ja
d d7 "--sub ext/test.vtt" --sub "$subs/ext/test.vtt"
echo

echo "### E. Text encodings"
echo
echo "| File | Options | Loaded | Drawn at 2 s |"; echo "|---|---|---|---|"
e() {  # e <tag> <file> <label> <options...>
  local tag=$1 f=$2 label=$3; shift 3
  cap $tag "$nitid" "$sintel" 2.0 -- --sub "$subs/ext/$f" "$@"
  printf "| %s | %s | %s | %s |\n" "$f" "$label" "$(grep -oE 'subtitles: (loaded .*|.*)' "$out/$tag.log" | head -1)" \
    "$( [ -f "$out/${tag}_2.00s.ppm" ] && img diff "$out/${tag}_2.00s.ppm" "$out/ref_2.00s.ppm")"
}
e e1 utf16.srt "auto"
e e2 cp1252.srt "auto"
e e3 cp1256.srt "auto (read as Windows-1252: wrong letters)"
e e4 cp1256.srt "--sub-style encoding=WINDOWS-1256" --sub-style encoding=WINDOWS-1256
e e5 broken.srt "auto"
e e6 test.ass "(ASS file)"
e e7 test.sup "(PGS file)"
echo

echo "### F. Style (line one at 2 s)"
echo
echo "| Style | Drawn |"; echo "|---|---|"
f() {  # f <tag> <label> <options...>
  local tag=$1 label=$2; shift 2
  cap $tag "$nitid" "$sintel" 2.0 -- --sub "$subs/ext/utf8.srt" "$@"
  printf "| %s | %s |\n" "$label" "$(img diff "$out/${tag}_2.00s.ppm" "$out/ref_2.00s.ppm")"
}
f f0 "default (size 52, white, outline 3, shadow 1, height 4 %)"
f f1 "size=80" --sub-style size=80
f f2 "colour=FFFF00FF (yellow), bold=yes" --sub-style colour=FFFF00FF bold=yes
f f3 "background=yes, background_colour=2040C0FF (an opaque blue box)" --sub-style background=yes background_colour=2040C0FF
f f4 "position=25" --sub-style position=25
f f5 "font=Liberation Serif" --sub-style "font=Liberation Serif"
cap f6 "$nitid" "$mkv" 6.0 -- --sub-track 2 --sub-style own_style_for_ass=yes
printf "| %s | %s |\n" "MKV track 2 (ASS), own_style_for_ass=yes, at 6 s" "$(img diff "$out/f6_6.00s.ppm" "$out/refm_6.00s.ppm")"
# Black bars: a 1280x900 window (bars above / below the picture).
timeout 60 "$nitid" "$sintel" --width 1280 --height 900 --no-audio --frame-gen off --upscale off --capture-at 2.0 --capture-prefix "$out/g0" --sub-track off > /dev/null 2>&1
timeout 60 "$nitid" "$sintel" --width 1280 --height 900 --no-audio --frame-gen off --upscale off --capture-at 2.0 --capture-prefix "$out/g1" --sub "$subs/ext/utf8.srt" --sub-style position=0 > /dev/null 2>&1
timeout 60 "$nitid" "$sintel" --width 1280 --height 900 --no-audio --frame-gen off --upscale off --capture-at 2.0 --capture-prefix "$out/g2" --sub "$subs/ext/utf8.srt" --sub-style position=0 use_black_bars=yes > /dev/null 2>&1
printf "| %s | %s |\n" "1280x900 window (picture rows 90..809), position=0" "$(img diff "$out/g1_2.00s.ppm" "$out/g0_2.00s.ppm")"
printf "| %s | %s |\n" "the same, use_black_bars=yes" "$(img diff "$out/g2_2.00s.ppm" "$out/g0_2.00s.ppm")"
echo

echo "### G. Seek (at 1 s of the run to 9.5 s; line three at 10 s)"
echo
cap g "$nitid" "$sintel" 10.0 -- --sub "$subs/ext/utf8.srt" --test-seek 1:9.5
echo "- drawn at 10 s after the seek: $(img diff "$out/g_10.00s.ppm" "$out/ref_10.00s.ppm")"
cap gm "$nitid" "$mkv" 10.0 -- --sub-track 1 --test-seek 1:9.5
echo "- the MKV's own SRT track (read from the video's demuxer), the same: $(img diff "$out/gm_10.00s.ppm" "$out/refm_10.00s.ppm")"
cap gp "$nitid" "$mkv" 10.0 -- --sub-track 3 --test-seek 1:9.5
echo "- the MKV's PGS track, the same: $(img diff "$out/gp_10.00s.ppm" "$out/refm_10.00s.ppm")"
cap gj "$nitid" "$mkv" 3.0 -- --sub-track off --test-key 1.6:J
echo "- track 1 chosen with J at ~1.6 s (its line one began at 1 s), at 3 s: $(img diff "$out/gj_3.00s.ppm" "$out/refm_3.00s.ppm")"
echo

echo "### H. Default settings (VSR + frame generation per refresh): the text on real and generated frames"
echo
echo "Pure white pixels below row 480 (the text's inside; the video there is grey):"
echo
echo "| Run | 2.00 s | 2.01 s | 2.02 s | 2.03 s | 2.04 s |"; echo "|---|---|---|---|---|---|"
timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --upscale off --sub "$subs/ext/utf8.srt" \
  --capture-at 2.0 2.01 2.02 2.03 2.04 --capture-prefix "$out/h0" > /dev/null 2>&1
timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --sub "$subs/ext/utf8.srt" \
  --capture-at 2.0 2.01 2.02 2.03 2.04 --capture-prefix "$out/h1" > "$out/h1.log" 2>&1
for tag in h0 h1; do
  printf "| %s |" "$( [ $tag = h0 ] && echo "frame gen off" || echo "VSR + frame gen")"
  for t in 2.00 2.01 2.02 2.03 2.04; do printf " %s |" "$( [ -f "$out/${tag}_${t}s.ppm" ] && img white "$out/${tag}_${t}s.ppm" 480 || echo -)"; done
  echo
done
echo

echo "### I. nitid-qt: the same pictures"
echo
echo "| Capture | nitid-qt vs nitid |"; echo "|---|---|"
cap qa "$qt" "$sintel" 2.0 6.0 10.0 -- --sub "$subs/ext/utf8.srt"
for t in 2.00 6.00 10.00; do printf "| external SRT, %s s | %s |\n" $t "$(img same "$out/qa_${t}s.ppm" "$out/a_${t}s.ppm")"; done
cap qc2 "$qt" "$mkv" 6.0 -- --sub-track 2
printf "| MKV ASS track, 6 s | %s |\n" "$(img same "$out/qc2_6.00s.ppm" "$out/c2_6.00s.ppm")"
cap qc3 "$qt" "$mkv" 10.0 -- --sub-track 3
printf "| MKV PGS track, 10 s | %s |\n" "$(img same "$out/qc3_10.00s.ppm" "$out/c3_10.00s.ppm")"
cap qf3 "$qt" "$sintel" 2.0 -- --sub "$subs/ext/utf8.srt" --sub-style background=yes background_colour=2040C0FF
printf "| background box, 2 s | %s |\n" "$(img same "$out/qf3_2.00s.ppm" "$out/f3_2.00s.ppm")"
echo

echo "### J. Keys and subtitles.conf"
echo
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  rm -rf "$out/cfg"; mkdir -p "$out/cfg"
  timeout 40 "$bin" "$mkv" "${fixed[@]}" --sub-track 1 --quit-after 5 --test-key 1:J 1.5:J 2:Y 2.5:Y 3:= 3.2:= 3.4:- > "$out/j_$app.log" 2>&1
  echo "$app:"
  echo '```'
  grep -E '^(test key|Subtitles)' "$out/j_$app.log" | grep -v '^Subtitles: [0-9]'
  echo "subtitles.conf: $(grep -E '^(delay_ms|visible) ' "$out/cfg/nitid/subtitles.conf" 2>/dev/null | tr '\n' ' ')"
  echo '```'
done
echo

echo "### K. Burnt in: a recording (F9 / --record) and an export"
echo
timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --upscale off --sub "$subs/ext/utf8.srt" \
  --sub-style burn_in=yes --record "$out/rec.mkv" --quit-after 7 > "$out/k1.log" 2>&1
timeout 60 "$nitid" "$sintel" --width 1280 --height 720 --no-audio --frame-gen off --upscale off --sub "$subs/ext/utf8.srt" \
  --record "$out/rec0.mkv" --quit-after 7 > "$out/k0.log" 2>&1
for f in rec rec0; do ffmpeg -v error -y -ss 2.0 -i "$out/$f.mkv" -frames:v 1 "$out/$f.png"; done
echo "- recording with burn_in=yes vs without, frame at 2 s: $(img diff "$out/rec.png" "$out/rec0.png")"
"$cli" export "$mkv" -o "$out/exp.mkv" --sub-track 2 --start 4 --duration 3 --upscale off --frame-gen off > "$out/k2.log" 2>&1
"$cli" export "$mkv" -o "$out/exp0.mkv" --start 4 --duration 3 --upscale off --frame-gen off > /dev/null 2>&1
for f in exp exp0; do ffmpeg -v error -y -ss 2.0 -i "$out/$f.mkv" -frames:v 1 "$out/$f.png"; done
echo "- nitid-cli export --sub-track 2 (ASS) vs without, at 6 s of the video: $(img diff "$out/exp.png" "$out/exp0.png")"
grep -E '^Subtitles' "$out/k2.log" | sed 's/^/  - /'
python3 -c "from PIL import Image; im = Image.open(\"$out/exp.png\"); im.thumbnail((960, 540)); im.save(\"$here/export-ass.png\")"
echo

echo "### L. Pacing with subtitles (default settings, 1920x1080 window, 12 s)"
echo
echo "| Run | Display |"; echo "|---|---|"
for x in "off --sub-track off" "external SRT --sub $subs/ext/utf8.srt" "MKV ASS --sub-track 2"; do
  label=${x%% --*}; opts=--${x#* --}
  [ "$label" = "external" ] && label="external SRT"
  timeout 60 "$nitid" $( [ "$label" = "MKV ASS" ] && echo "$mkv" || echo "$sintel") --width 1920 --height 1080 --no-audio --quit-after 12 $opts > "$out/l.log" 2>&1
  printf "| %s | %s |\n" "$label" "$(grep -E '^Display:' "$out/l.log" | sed 's/^Display: *//')"
done
