#!/usr/bin/env bash
# Test media for the 0.13 tests (made here with FFmpeg, nothing downloaded), in results/media/v0.13/:
#   tracks.mkv        24 s, 1280x720, three sound tracks and four chapters:
#                       sound 1  English, 440 Hz, AAC stereo (default)
#                       sound 2  Japanese "Commentary", 880 Hz, AAC stereo
#                       sound 3  Spanish, 660 Hz, AC-3 5.1
#                       chapters at 0 s "Opening", 6 s "The Middle", 12 s (no title), 18 s "Chapter 04 - End"
#   series/           a folder like a downloaded season: "Show - Episode 1.mp4", "... 2.mp4", "... 10.mp4" (4 s each,
#                     red / green / blue, 300 / 500 / 700 Hz), plus notes.txt and a hidden .partial.mp4 (not videos
#                     of the playlist)
#   long.mp4          60 s, 960x540, 440 Hz (resume tests)
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../.." && pwd)
out="$root/results/media/v0.13"
mkdir -p "$out/series"
cd "$out"
ff() { ffmpeg -v error -y "$@"; }

cat > chapters.txt <<'META'
;FFMETADATA1
[CHAPTER]
TIMEBASE=1/1000
START=0
END=6000
title=Opening
[CHAPTER]
TIMEBASE=1/1000
START=6000
END=12000
title=The Middle
[CHAPTER]
TIMEBASE=1/1000
START=12000
END=18000
[CHAPTER]
TIMEBASE=1/1000
START=18000
END=24000
title=Chapter 04 - End
META
ff -f lavfi -i testsrc2=size=1280x720:rate=24 -f lavfi -i "sine=frequency=440:sample_rate=48000" \
   -f lavfi -i "sine=frequency=880:sample_rate=48000" -f lavfi -i "sine=frequency=660:sample_rate=48000" \
   -i chapters.txt -t 24 -map 0:v -map 1:a -map 2:a -map 3:a -map_metadata 4 -map_chapters 4 \
   -c:v libx264 -pix_fmt yuv420p -c:a:0 aac -b:a:0 160k -ac:a:0 2 -c:a:1 aac -b:a:1 160k -ac:a:1 2 -c:a:2 ac3 -b:a:2 384k -ac:a:2 6 \
   -metadata:s:a:0 language=eng -metadata:s:a:1 language=jpn -metadata:s:a:1 title=Commentary -metadata:s:a:2 language=spa \
   -disposition:a:0 default -disposition:a:1 0 -disposition:a:2 0 tracks.mkv
rm chapters.txt

ep() {  # ep <number> <colour> <frequency>
  ff -f lavfi -i "color=c=$2:size=640x360:rate=30" -f lavfi -i "sine=frequency=$3:sample_rate=48000" -t 4 \
     -c:v libx264 -pix_fmt yuv420p -c:a aac -b:a 128k "series/Show - Episode $1.mp4"
}
ep 1 red 300
ep 2 green 500
ep 10 blue 700
echo "not a video" > series/notes.txt
cp "series/Show - Episode 1.mp4" "series/.partial.mp4"

ff -f lavfi -i testsrc2=size=960x540:rate=30 -f lavfi -i "sine=frequency=440:sample_rate=48000" -t 60 \
   -c:v libx264 -pix_fmt yuv420p -c:a aac -b:a 128k long.mp4
echo "made $(ls "$out" | tr '\n' ' ')in $out"
