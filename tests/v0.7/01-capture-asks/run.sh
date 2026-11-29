#!/usr/bin/env bash
# 0.7 step 1: screen capture asks every time. Runs the player's screen capture twice (3 s each) against the real
# portal while dbus-monitor records the portal calls, in a temporary XDG_STATE_HOME that holds an old saved choice.
# Checks: the old token is deleted, SelectSources carries no persist_mode / restore_token, the desktop shows its dialog
# (whether a person picks something or not), and the session (or the pending request) is closed at the end.
# PRIVACY: numbers and D-Bus method names only; nothing captured is saved or shown (no --capture-at).
#   tests/v0.7/01-capture-asks/run.sh
set -uo pipefail
source "$(dirname "$0")/../common.sh"
tmp=$(mktemp -d); trap 'rm -rf "$tmp"' EXIT
mkdir -p "$tmp/state/nitid"
echo "an-old-restore-token" > "$tmp/state/nitid/screencast-token"
for run in 1 2; do
  echo "== run $run"
  (timeout 9 dbus-monitor --session "interface='org.freedesktop.portal.ScreenCast'" "interface='org.freedesktop.portal.Request'" \
     "interface='org.freedesktop.portal.Session'" > "$tmp/mon$run.txt" 2>&1 &)
  sleep 0.5
  out=$(XDG_STATE_HOME="$tmp/state" timeout 30 "$nitid" --capture-screen --quit-after 3 --width 640 --height 360 2>&1)
  sleep 6
  echo "  saved choice left: $([ -f "$tmp/state/nitid/screencast-token" ] && echo yes || echo no)"
  echo "  status: $(grep -oE "choose a screen or window in the desktop's dialog|the desktop remembered your choice" <<<"$out" | head -1)"
  echo "  person picked a screen/window: $(grep -q 'PipeWire node' <<<"$out" && echo yes || echo "no (dialog withdrawn at quit)")"
  echo "  SelectSources with persist_mode / restore_token: $(grep -cE 'string "(persist_mode|restore_token)"' "$tmp/mon$run.txt")"
  echo "  portal calls: $(grep -oE 'member=(CreateSession|SelectSources|Start|Close)' "$tmp/mon$run.txt" | cut -d= -f2 | paste -sd' ')"
done
