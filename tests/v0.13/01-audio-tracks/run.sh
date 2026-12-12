#!/usr/bin/env bash
# 0.13 step 1: choosing the sound track in nitid, nitid-qt, recordings and nitid-cli export. The sound goes to a
# private null sink (made and removed here with pactl, no root), never to the speakers, and is analysed from there.
#
#   tests/v0.13/01-audio-tracks/run.sh [bin dir]     (default: the developer build's apps)
#
#  A. The track list at start, and --audio-track (a number, a language) in both players: the tone heard.
#  B. Switching while playing (key A twice): 440 -> 880 -> 660 Hz, A/V still in sync.
#  C. The language chosen by hand is kept for the next file of the playlist (F8).
#  D. nitid-cli export --audio-track 2 / es: the track copied (codec, channels, language, tone).
#  E. A recording (--record) after --audio-track 3 copies that track.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then
  nitid="$1/nitid"; qt="$1/nitid-qt"; cli="$1/nitid-cli"
else
  nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; cli="$root/build/apps/nitid-cli/nitid-cli"
fi
media="$root/results/media/v0.13"
[ -f "$media/tracks.mkv" ] || "$here/../make-media.sh" > /dev/null
tones="python3 $here/../tones.py"
out=/tmp/nitid-v013-01
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state" "$out/pl"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
cp "$media/tracks.mkv" "$out/pl/a.mkv"; cp "$media/tracks.mkv" "$out/pl/b.mkv"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then echo "a GPU program is running (a game?): not running"; exit 1; fi
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
trap 'pactl unload-module $mod' EXIT
export PIPEWIRE_NODE=$sink
fail=0
check() {  # check <what> <got> <expected>
  if [ "$2" = "$3" ]; then echo "| $1 | $2 | ✅ |"; else echo "| $1 | $2 (expected $3) | ❌ |"; fail=1; fi
}
listen() {  # listen <name> <command...>: runs it while recording the null sink
  parec -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/$1.raw" & local rp=$!
  sleep 0.4
  "${@:2}" > "$out/$1.log" 2>&1
  sleep 0.3; kill $rp; wait $rp 2>/dev/null
}

echo "## nitid $("$nitid" --version), $(date -I)"
echo
echo "tracks.mkv: sound 1 English 440 Hz AAC stereo (default), 2 Japanese \"Commentary\" 880 Hz AAC stereo, 3 Spanish 660 Hz AC-3 5.1"
echo
echo "### A. The track list, and --audio-track"
echo
timeout 60 "$nitid" "$media/tracks.mkv" --no-folder --width 640 --height 360 --quit-after 2 > "$out/a_list.log" 2>&1
echo '```'; sed -n '/^Sound tracks/,/^Sound:/p' "$out/a_list.log"; echo '```'
echo
echo "| App, option | Tone heard | |"; echo "|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  for opt in "" "--audio-track 2" "--audio-track 3" "--audio-track ja" "--audio-track spa"; do
    name="a_${app}_$(echo "${opt:-default}" | tr -c 'a-z0-9\n' '_')"
    listen "$name" timeout 60 "$bin" "$media/tracks.mkv" --no-folder --width 640 --height 360 --start 1 --quit-after 3 $opt
    want=440; case "$opt" in *2|*ja) want=880;; *3|*spa) want=660;; esac
    check "$app ${opt:-(default)}" "$($tones "$out/$name.raw" --main) Hz" "$want Hz"
  done
done
echo

echo "### B. Switching while playing: key A at 2 s and 4 s of the run"
echo
echo "| App | Tones heard, in order | A/V at the end | |"; echo "|---|---|---|---|"
for app in nitid nitid-qt; do
  bin=$nitid; [ $app = nitid-qt ] && bin=$qt
  listen "b_$app" timeout 60 "$bin" "$media/tracks.mkv" --no-folder --width 640 --height 360 --quit-after 6.5 --test-key 2:A --test-key 4:A
  seq=$($tones "$out/b_$app.raw" | sed -E 's/ Hz [0-9.]+ s//g')
  av=$(grep -oP '^Sound: +\KA/V [^,]+' "$out/b_$app.log")
  ok=❌; [ "$seq" = "440 -> 880 -> 660" ] && ok=✅ || fail=1
  echo "| $app | $($tones "$out/b_$app.raw") | $av | $ok |"
done
echo
echo '```'; grep -h "^Sound track:" "$out/b_nitid.log"; echo '```'
echo

echo "### C. The language chosen by hand, for the next file (a.mkv: A at 1.5 s -> Japanese; F8 at 3 s -> b.mkv)"
echo
listen c timeout 60 "$nitid" "$out/pl/a.mkv" --width 640 --height 360 --quit-after 6 --test-key 1.5:A --test-key 3:F8
echo '```'; grep -E "^Opened|^Sound track|^  \*" "$out/c.log"; echo '```'
echo
echo "| Check | Result | |"; echo "|---|---|---|"
check "Tones heard" "$($tones "$out/c.raw" | sed -E 's/ Hz [0-9.]+ s//g')" "440 -> 880"
check "b.mkv starts with" "$(grep -A4 'Opened b.mkv' "$out/c.log" | grep -oP '^  \*\d \K.*')" "Japanese · Commentary · AAC stereo"
echo

echo "### D. nitid-cli export --audio-track"
echo
echo "| Option | Sound in the file | Tone | |"; echo "|---|---|---|---|"
for opt in "" "2" "es" "3"; do
  f="$out/d_${opt:-default}.mkv"
  timeout 120 "$cli" export "$media/tracks.mkv" -o "$f" --duration 3 -q ${opt:+--audio-track $opt} > "$out/d_${opt:-default}.log" 2>&1
  desc=$(ffprobe -v error -select_streams a -show_entries stream=codec_name,channels:stream_tags=language -of csv=p=0 "$f")
  ffmpeg -v error -i "$f" -map 0:a:0 -ac 1 -ar 48000 -f f32le -y "$out/d.raw"
  tone=$($tones "$out/d.raw" --main)
  want="aac,2,eng 440"; case "$opt" in 2) want="aac,2,jpn 880";; es|3) want="ac3,6,spa 660";; esac
  ok=❌; [ "$desc $tone" = "$want" ] && ok=✅ || fail=1
  echo "| ${opt:-(default)} | $desc | $tone Hz | $ok |"
done
echo

echo "### E. Recording in the player after --audio-track 3"
echo
timeout 60 "$nitid" "$media/tracks.mkv" --no-folder --width 640 --height 360 --audio-track 3 --record "$out/e.mkv" --quit-after 3 > "$out/e.log" 2>&1
desc=$(ffprobe -v error -select_streams a -show_entries stream=codec_name,channels:stream_tags=language -of csv=p=0 "$out/e.mkv")
echo "| Check | Result | |"; echo "|---|---|---|"
check "The recording's sound" "$desc" "ac3,6,spa"
echo
[ $fail = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
