#!/usr/bin/env bash
# 0.14 step 1: the desktop's media controls (MPRIS) in nitid and nitid-qt, through the real session bus (what KDE's
# media widget, the lock screen and the media keys use). Sound to a private null sink (pactl, no root), never the
# speakers; settings and positions in private folders.
#
#   tests/v0.14/01-mpris/run.sh [bin dir]     (default: the developer build's apps)
#
# Media: tests/v0.13/make-media.sh (long.mp4: 60 s, 440 Hz; series/: "Show - Episode 2.mp4", 4 s).
#  A. Found on the bus; what the desktop shows (name, icon, title, length, file, playing, previous / next).
#  B. Every request: Pause, Play, PlayPause, Seek, SetPosition, Volume, Rate, Next, Previous, Stop, OpenUri.
#  C. The signals the desktop follows (PropertiesChanged, Seeked).
#  D. Window minimized (through KWin's scripting, only the test window): requests still work, the sound stops on Pause.
#  E. Quit from the desktop; --no-mpris.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
if [ -n "${1:-}" ]; then nitid="$1/nitid"; qt="$1/nitid-qt"
else nitid="$root/build/apps/nitid/nitid"; qt="$root/build/apps/nitid-qt/nitid-qt"; fi
media="$root/results/media/v0.13"
[ -f "$media/long.mp4" ] || "$here/../../v0.13/make-media.sh" > /dev/null
long="$media/long.mp4"
ep2="$media/series/Show - Episode 2.mp4"
tones="python3 $here/../../v0.13/tones.py"
out=/tmp/nitid-v014-01
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
export XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then echo "a GPU program is running (a game?): not running"; exit 1; fi
sink=nitid_test_sink
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
pid=; mon=
cleanup() { [ -n "$mon" ] && kill $mon 2>/dev/null; [ -n "$pid" ] && kill $pid 2>/dev/null; pactl unload-module $mod; }
trap cleanup EXIT
export PIPEWIRE_NODE=$sink
fail=0
check() {  # check <what> <got> <expected>
  if [ "$2" = "$3" ]; then echo "| $1 | $2 | ✅ |"; else echo "| $1 | $2 (expected $3) | ❌ |"; fail=1; fi
}
P=/org/mpris/MediaPlayer2
I=org.mpris.MediaPlayer2.Player
prop() { busctl --user get-property "$n" $P "${2:-$I}" "$1" 2>/dev/null | cut -d' ' -f2- | tr -d '"'; }
call() { busctl --user call "$n" $P $I "$@" > /dev/null; }
setp() { busctl --user set-property "$n" $P $I "$1" d "$2"; }
pos() { prop Position | awk '{printf "%.1f", $1 / 1e6}'; }
meta() { busctl --user get-property "$n" $P $I Metadata 2>/dev/null | grep -oP "\"$1\" [a-z] \K(\"[^\"]*\"|[0-9]+)" | tr -d '"'; }
near() { awk -v a="$1" -v b="$2" -v t="$3" 'BEGIN { d = a - b; if (d < 0) d = -d; print (a != "" && d <= t) ? "yes" : "no (" a ")" }'; }
wait_for() {  # wait_for <seconds> <command...>: until the command succeeds
  local end=$((SECONDS + $1)); shift
  until "$@" 2>/dev/null; do [ $SECONDS -ge $end ] && return 1; sleep 0.2; done
}
minimize() {  # KWin scripting: minimize the window of process $1 (only the test's own window)
  local js=$out/min.js
  echo "for (const w of workspace.windowList()) if (w.pid == $1) w.minimized = true;" > "$js"
  local id; id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$js" nitid-test-min)
  qdbus6 org.kde.KWin /Scripting/Script$id org.kde.kwin.Script.run > /dev/null 2>&1 ||
    qdbus6 org.kde.KWin /$id org.kde.kwin.Script.run > /dev/null 2>&1
  sleep 0.3
  qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript nitid-test-min > /dev/null
}
minimized() {  # is the window of process $1 minimized? (asked through a KWin script printing to the journal)
  local js=$out/ask.js tag="nitid-test-$RANDOM"
  echo "for (const w of workspace.windowList()) if (w.pid == $1) print('$tag ' + w.minimized);" > "$js"
  local id; id=$(qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.loadScript "$js" nitid-test-ask)
  qdbus6 org.kde.KWin /Scripting/Script$id org.kde.kwin.Script.run > /dev/null 2>&1 ||
    qdbus6 org.kde.KWin /$id org.kde.kwin.Script.run > /dev/null 2>&1
  sleep 0.5
  qdbus6 org.kde.KWin /Scripting org.kde.kwin.Scripting.unloadScript nitid-test-ask > /dev/null
  journalctl --user --since "-10s" -o cat 2>/dev/null | grep -oP "$tag \K\w+" | tail -1
}

echo "## nitid $("$nitid" --version), $(date -I)"
echo
for app in nitid nitid-qt; do
  bin=$nitid; id="Nitid"; [ $app = nitid-qt ] && bin=$qt && id="Nitid Qt"
  log=$out/$app.log
  stdbuf -oL "$bin" "$long" "$ep2" --width 640 --height 360 --stats > "$log" 2>&1 &
  pid=$!
  n=org.mpris.MediaPlayer2.nitid.instance$pid
  wait_for 30 busctl --user status "$n" > /dev/null
  wait_for 30 sh -c "busctl --user get-property $n $P $I PlaybackStatus | grep -q Playing"
  gdbus monitor --session -d "$n" > "$out/$app.signals" 2>&1 & mon=$!
  sleep 1

  echo "### $app"
  echo
  echo "| Check | Result | |"; echo "|---|---|---|"
  # A. What the desktop shows
  check "A: on the bus as" "$(busctl --user list --no-pager | grep -oP "org\.mpris\.MediaPlayer2\.nitid\.instance$pid")" "$n"
  check "A: Identity / DesktopEntry" "$(prop Identity org.mpris.MediaPlayer2) / $(prop DesktopEntry org.mpris.MediaPlayer2)" "$id / $app"
  check "A: title, length" "$(meta xesam:title), $(meta mpris:length)" "long, 60000000"
  check "A: file" "$(meta xesam:url)" "file://$long"
  check "A: status, previous / next" "$(prop PlaybackStatus), $(prop CanGoPrevious) / $(prop CanGoNext)" "Playing, false / true"
  p1=$(pos); sleep 1; p2=$(pos)
  check "A: position moves (1 s)" "$(near "$(awk -v a="$p1" -v b="$p2" 'BEGIN{print b - a}')" 1 0.3)" yes
  # B. Requests
  call Pause; sleep 0.5; p1=$(pos); sleep 1; p2=$(pos)
  check "B: Pause: status, position stays" "$(prop PlaybackStatus), $(near "$p2" "$p1" 0.05)" "Paused, yes"
  call Play; sleep 0.5
  check "B: Play" "$(prop PlaybackStatus)" Playing
  p1=$(pos); call Seek x 10000000; sleep 0.5
  check "B: Seek +10 s" "$(near "$(pos)" "$(awk -v a="$p1" 'BEGIN{print a + 10.5}')" 0.6)" yes
  call SetPosition ox "$(meta mpris:trackid)" 30000000; sleep 0.5
  check "B: SetPosition 30 s" "$(near "$(pos)" 30.5 0.6)" yes
  call SetPosition ox /org/nitid/track/999 5000000; sleep 0.5
  check "B: SetPosition for another file: ignored" "$(near "$(pos)" 31 0.6)" yes
  setp Volume 0.5; sleep 0.3
  check "B: Volume 0.5" "$(prop Volume)" 0.5
  setp Rate 1.5; sleep 0.3
  check "B: Rate 1.5 (and the player's \"Speed\" line)" "$(prop Rate), $(grep -c '^Speed 1.5x' "$log")" "1.5, 1"
  setp Rate 1; setp Volume 1
  call Next; sleep 1.5
  check "B: Next: title, previous / next" "$(meta xesam:title), $(prop CanGoPrevious) / $(prop CanGoNext)" "Show - Episode 2, true / false"
  call Previous; sleep 1.5
  check "B: Previous: title" "$(meta xesam:title)" long
  call PlayPause; sleep 0.4; a=$(prop PlaybackStatus); call PlayPause; sleep 0.4
  check "B: PlayPause twice" "$a, $(prop PlaybackStatus)" "Paused, Playing"
  call Seek x 20000000; sleep 0.5; call Stop; sleep 0.5
  check "B: Stop: paused at the start" "$(prop PlaybackStatus), $(near "$(pos)" 0 0.2)" "Paused, yes"
  call Play; sleep 0.3
  busctl --user call "$n" $P $I OpenUri s "file://${ep2// /%20}" > /dev/null; sleep 1.5
  check "B: OpenUri (file:// with %20)" "$(meta xesam:title)" "Show - Episode 2"
  check "B: OpenUri http://: refused" "$(busctl --user call "$n" $P $I OpenUri s http://example.com/a.mp4 2>&1 | head -1)" \
    "Call failed: Only local files (file://) can be opened"
  call Previous; sleep 1.5
  # C. Signals
  check "C: PropertiesChanged (PlaybackStatus Paused)" "$(grep -c "'PlaybackStatus': <'Paused'>" "$out/$app.signals" | awk '{print ($1 > 0) ? "seen" : "none"}')" seen
  check "C: PropertiesChanged (Metadata of Episode 2)" "$(grep -c "PropertiesChanged.*'xesam:title': <'Show - Episode 2'>" "$out/$app.signals" | awk '{print ($1 > 0) ? "seen" : "none"}')" seen
  check "C: Seeked" "$(grep -c 'Player.Seeked' "$out/$app.signals" | awk '{print ($1 >= 2) ? "seen" : "none"}')" seen
  # D. Minimized
  minimize $pid
  m=$(minimized $pid)
  parec --latency-msec=50 -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/${app}_min_playing.raw" & rp=$!; sleep 1.5; kill $rp; wait $rp 2>/dev/null
  t0=$(date +%s.%N); call Pause; t1=$(date +%s.%N); sleep 0.6
  parec --latency-msec=50 -d $sink.monitor --format=float32le --rate=48000 --channels=1 --raw > "$out/${app}_min_paused.raw" & rp=$!; sleep 1.5; kill $rp; wait $rp 2>/dev/null
  check "D: window minimized" "${m:-unknown}" true
  check "D: playing while minimized (heard)" "$($tones "$out/${app}_min_playing.raw" --main)" 440
  check "D: Pause answered at once" "$(awk -v a="$t0" -v b="$t1" 'BEGIN{print (b - a < 0.5) ? "yes" : "no (" b - a " s)"}')" yes
  check "D: Pause: status, sound stops" "$(prop PlaybackStatus), $($tones "$out/${app}_min_paused.raw")" "Paused, silence"
  call Play; sleep 0.5
  check "D: Play while minimized" "$(prop PlaybackStatus)" Playing
  # E. Quit
  kill $mon 2>/dev/null; mon=
  busctl --user call "$n" $P org.mpris.MediaPlayer2 Quit > /dev/null
  end=$((SECONDS + 10)); while kill -0 $pid 2>/dev/null && [ $SECONDS -lt $end ]; do sleep 0.2; done
  if kill -0 $pid 2>/dev/null; then code="still running"; kill $pid; wait $pid 2>/dev/null; else wait $pid; code=$?; fi
  pid=
  check "E: Quit: exits (code), gone from the bus" "$code, $(busctl --user list --no-pager | grep -c "$n")" "0, 0"
  echo
  echo "Requests as the player printed them: $(grep -oP '^Media controls: \K.*' "$log" | paste -sd ';' | sed 's/;/; /g')"
  echo
done

echo "### --no-mpris"
echo
timeout 60 "$nitid" "$long" --width 640 --height 360 --quit-after 4 --no-mpris > "$out/nompris.log" 2>&1 & p=$!
sleep 3
names=$(busctl --user list --no-pager | grep -c "nitid.instance$p")
wait $p
echo "| Check | Result | |"; echo "|---|---|---|"
check "Not on the bus" "$names" 0
echo
[ $fail = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
