#!/usr/bin/env bash
# Test media for the 0.11 subtitle tests (made here, nothing downloaded), in results/media/subtitle-tests/:
#   sintel_subs.mkv       the Sintel trailer (video + sound) with four subtitle tracks and an attached font:
#                         1 English SRT (default), 2 French ASS (own styles, a positioned sign at the top),
#                         3 English PGS (boxes), 4 Japanese SRT (forced)
#   sintel_subs.en.srt    found next to the video (auto-load)
#   ext/                  external files: UTF-8 / UTF-16 / Windows-1252 SRT, WebVTT, ASS, PGS (.sup)
# Line times (all files): 1-4 s, 5-8 s, 9-12 s (two rows), 14-18 s.
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/results/media/subtitle-tests"
mkdir -p "$out/ext"
cd "$out"

srt() {  # srt <tag>: four lines
  printf '1\n00:00:01,000 --> 00:00:04,000\n%s line one\n\n2\n00:00:05,000 --> 00:00:08,000\n<i>%s</i> line two\n\n3\n00:00:09,000 --> 00:00:12,000\n%s line three\nsecond row\n\n4\n00:00:14,000 --> 00:00:18,000\n%s line four\n' "$1" "$1" "$1" "$1"
}
srt "English" > en.srt
printf '1\n00:00:02,000 --> 00:00:06,000\n[Japanese sign]\n' > ja_forced.srt
cat > fr.ass <<'ASS'
[Script Info]
ScriptType: v4.00+
PlayResX: 1920
PlayResY: 1080
ScaledBorderAndShadow: yes

[V4+ Styles]
Format: Name, Fontname, Fontsize, PrimaryColour, SecondaryColour, OutlineColour, BackColour, Bold, Italic, Underline, StrikeOut, ScaleX, ScaleY, Spacing, Angle, BorderStyle, Outline, Shadow, Alignment, MarginL, MarginR, MarginV, Encoding
Style: Default,Liberation Serif,64,&H0000FFFF,&H000000FF,&H00400000,&H80000000,0,0,0,0,100,100,0,0,1,4,2,2,40,40,50,1
Style: Sign,Liberation Mono,48,&H00FFFFFF,&H000000FF,&H00000000,&H00000000,-1,0,0,0,100,100,0,0,1,3,0,8,10,10,10,1

[Events]
Format: Layer, Start, End, Style, Name, MarginL, MarginR, MarginV, Effect, Text
Dialogue: 0,0:00:01.00,0:00:04.00,Default,,0,0,0,,Français ligne un
Dialogue: 0,0:00:05.00,0:00:08.00,Default,,0,0,0,,Français ligne deux
Dialogue: 1,0:00:05.00,0:00:08.00,Sign,,0,0,0,,{\pos(960,120)}PANNEAU EN HAUT
Dialogue: 0,0:00:09.00,0:00:12.00,Default,,0,0,0,,Français ligne trois\NDeuxième rangée
Dialogue: 0,0:00:14.00,0:00:18.00,Default,,0,0,0,,Français ligne quatre
ASS
"$here/make_sup.py" en.sup 1:4:one 5:8:two-two 9:12:three-three-three 14:18:four
ffmpeg -v error -y -i "$root/results/media/sintel_trailer-1080p.mp4" -i en.srt -i fr.ass -i en.sup -i ja_forced.srt \
  -map 0:v -map 0:a -map 1 -map 2 -map 3 -map 4 -c copy \
  -metadata:s:s:0 language=eng -disposition:s:0 default \
  -metadata:s:s:1 language=fre -metadata:s:s:1 title="Dialogue + signs" -disposition:s:1 0 \
  -metadata:s:s:2 language=eng -metadata:s:s:2 title="PGS" -disposition:s:2 0 \
  -metadata:s:s:3 language=jpn -disposition:s:3 forced \
  -attach /usr/share/fonts/liberation/LiberationMono-Regular.ttf -metadata:s:t mimetype=font/ttf \
  sintel_subs.mkv
srt "Auto" > sintel_subs.en.srt

# External files
srt "UTF-8 ✓ ünïcödé" > ext/utf8.srt
srt "UTF-16 ✓ ünïcödé" | iconv -f UTF-8 -t UTF-16 > ext/utf16.srt          # (iconv writes a BOM)
srt "Café crème déjà" | iconv -f UTF-8 -t WINDOWS-1252 > ext/cp1252.srt
srt "Arabic سلام" | iconv -f UTF-8 -t WINDOWS-1256 > ext/cp1256.srt
{ echo "WEBVTT"; echo; srt "WebVTT" | sed -E 's/([0-9]),([0-9]{3})/\1.\2/g; /^[0-9]+$/d'; } > ext/test.vtt
cp fr.ass ext/test.ass
cp en.sup ext/test.sup
printf 'not a subtitle file\n' > ext/broken.srt
ls -la "$out" "$out/ext"
ffprobe -v error -show_entries stream=index,codec_type,codec_name:stream_tags=language,title:stream_disposition=default,forced -of compact sintel_subs.mkv
