#!/usr/bin/env bash
# 0.14.1: a message box when a player can't go on and there is no terminal to read why (nitid and nitid-qt).
#
#   tests/v0.14/03-error-popup/run.sh [bin dir]     (default: the developer build's apps)
#
#  A. No Vulkan driver (VK_ICD_FILENAMES pointing nowhere) and no CUDA device (CUDA_VISIBLE_DEVICES=-1), started
#     without a terminal: a message box (SDL -> zenity) with the reason and the fix, in short lines; once it is closed
#     the player exits with 1, and its output has the same text. These run on a private virtual KWin (kwin_wayland
#     --virtual, X11 off), so no message box shows on the desktop.
#  B. The same failure from a terminal (script gives a pseudo-terminal): no message box, the text in the terminal.
#  C. Things that are not failures, started like the app menu (systemd-run --user: no terminal, output to the
#     journal): a normal start, and a file that doesn't exist (the window says it can't be opened): no message box,
#     exit 0.
# The message box is checked through zenity's command line (no screenshots); the test closes it.
set -uo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=$(cd "$here/../../.." && pwd)
bin=${1:-}
if [ -n "$bin" ]; then progs=("$bin/nitid" "$bin/nitid-qt")
else progs=("$root/build/apps/nitid/nitid" "$root/build/apps/nitid-qt/nitid-qt"); fi
video="$root/results/media/lq_540p.mp4"
out=/tmp/nitid-v014-03
rm -rf "$out"; mkdir -p "$out/cfg" "$out/state"
cd /tmp
if nvidia-smi --query-compute-apps=name --format=csv,noheader | grep -vE "kwin|chrome|chromium|firefox" | grep -q .; then
  echo "a GPU program is running (a game?): not running"; exit 1
fi
command -v zenity > /dev/null || { echo "needs zenity (SDL's message box on Wayland)"; exit 1; }
pgrep -x zenity > /dev/null && { echo "a zenity window is open: close it first"; exit 1; }
sink=nitid_test_sink  # sound to a private null sink, never the speakers
mod=$(pactl load-module module-null-sink sink_name=$sink sink_properties=device.description=NitidTest)
kwin_wayland --virtual --no-lockscreen --socket nitid-test-wl-$$ --width 1280 --height 800 > "$out/kwin.log" 2>&1 &
kwin=$!
trap 'kill $kwin; pkill -f "socket nitid-test-wl-$$"; pactl unload-module $mod' EXIT  # (kwin re-executes itself)
sleep 3
fail=0
row() {  # row <case> <program> <result> <ok 0/1>
  if [ "$4" = 1 ]; then echo "| $1 | $2 | $3 | ✅ |"; else echo "| $1 | $2 | $3 | ❌ |"; fail=1; fi
}

# like_menu <unit> <env> <args...>: starts the player like the app menu, in the background; the exit code goes to
# $out/<unit>.rc
like_menu() {
  local unit=$1 env=$2; shift 2
  (systemd-run --user --wait --quiet --unit="$unit" -E XDG_CONFIG_HOME="$out/cfg" -E XDG_STATE_HOME="$out/state" \
     -E PIPEWIRE_NODE=$sink ${env:+-E "$env"} "$@" > /dev/null 2>&1; echo $? > "$out/$unit.rc") &
}
popup_of() {  # popup_of <pid>: zenity's --text under the player (one line per box line), waiting up to 20 s
  local z
  for _ in $(seq 40); do
    # (SDL first runs zenity --version: wait for the one with the text)
    z=$(pgrep -P "$1" -x zenity) && grep -qaF -- --text /proc/$z/cmdline && { python3 -I -c 'import sys; a = open(sys.argv[1], "rb").read().split(b"\0"); print(a[a.index(b"--text") + 1].decode())' /proc/$z/cmdline; return 0; }
    kill -0 "$1" 2> /dev/null || return 1
    sleep 0.5
  done
  return 1
}
rc_of() { for _ in $(seq 60); do [ -s "$out/$1.rc" ] && { cat "$out/$1.rc"; return; }; sleep 0.5; done; echo none; }

echo "## Nitid $("${progs[0]}" --version 2>/dev/null | head -1), commit $(git -C "$root" rev-parse --short HEAD), $(date -I)"
echo
echo "| Case | Program | Result | |"
echo "|---|---|---|---|"
n=0
for p in "${progs[@]}"; do
  name=$(basename "$p")
  for c in "VK_ICD_FILENAMES=/nonexistent.json|no Vulkan driver|Vulkan isn't working" \
           "CUDA_VISIBLE_DEVICES=-1|no CUDA device|can't start CUDA"; do
    IFS='|' read -r env what want <<< "$c"
    [ "$name" = nitid-qt ] && [ "${env%%=*}" = VK_ICD_FILENAMES ] && want="Vulkan isn't working"
    log="$out/$name-${env%%=*}.log"
    env -u DISPLAY WAYLAND_DISPLAY=nitid-test-wl-$$ PIPEWIRE_NODE=$sink XDG_CONFIG_HOME="$out/cfg" XDG_STATE_HOME="$out/state" \
      "$env" "$p" "$video" < /dev/null > "$log" 2>&1 &
    pid=$!
    if text=$(popup_of $pid); then
      longest=$(printf '%s\n' "$text" | awk '{ if (length > m) m = length } END { print m }')
      # Closed by the test (no clicks without screenshots): SDL takes a killed zenity for a failed one and tries again,
      # so keep closing until the player is gone. On the desktop, OK closes it at once.
      for _ in $(seq 20); do pkill -P $pid -x zenity; kill -0 $pid 2> /dev/null || break; sleep 0.5; done
      wait $pid; rc=$?
      said=$(grep -F "$name: " "$log" | head -1)
      ok=0; [[ "$text" == *"restart the PC"* && "$(printf '%s' "$text" | tr '\n' ' ')" == *"$want"* && "$longest" -le 90 \
               && "$rc" = 1 && "$said" == *"$want"* ]] && ok=1
      row "A. $what, no terminal" "$name" "message box: \"$(printf '%s\n' "$text" | paste -sd '~' | sed 's/~/<br>/g')\" (longest line $longest); exit $rc; output: the same text" $ok
    else
      wait $pid; rc=$?
      row "A. $what, no terminal" "$name" "no message box (exit $rc): $(head -1 "$log")" 0
    fi
  done

  # B. From a terminal
  term=$(timeout 30 script -qec "PIPEWIRE_NODE=$sink VK_ICD_FILENAMES=/nonexistent.json $p $video" /dev/null 2>&1 | tr -d '\r'); rc=${PIPESTATUS[0]}
  ok=0; [[ "$rc" = 1 && "$term" == *"Vulkan isn't working"* ]] && ! pgrep -x zenity > /dev/null && ok=1
  row "B. no Vulkan driver, from a terminal" "$name" "no message box; exit $rc; terminal: \"$(printf '%s' "$term" | grep -F "$name: " | head -1)\"" $ok

  # C. Not failures: a normal start, and a missing file (said in the window)
  for c in "normal start|$video" "a file that doesn't exist|/tmp/nitid-no-such-file.mp4"; do
    IFS='|' read -r what file <<< "$c"
    unit="nitid-test-$$-$((n += 1))"
    like_menu "$unit" "" "$p" "$file" --quit-after 4
    rc=$(rc_of "$unit")  # a message box would hold the player open: no exit code
    [ "$rc" = none ] && systemctl --user stop "$unit" 2> /dev/null
    said=$(journalctl --user -u "$unit" -o cat --no-pager | grep -F "Can't open" | head -1)
    ok=0; [ "$rc" = 0 ] && ok=1
    [ "$what" != "normal start" ] && [[ "$said" != *"nitid-no-such-file"* ]] && ok=0
    row "C. $what, from the app menu" "$name" "no message box; exit $rc${said:+; journal: \"$said\"}" $ok
  done
done
pgrep -x zenity > /dev/null && { echo; echo "a message box is still open"; fail=1; }
echo
[ "$fail" = 0 ] && echo "**All passed.**" || { echo "**FAILED.**"; exit 1; }
