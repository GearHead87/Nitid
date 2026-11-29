#!/usr/bin/env bash
# 0.8 step 3: configurable keys ($XDG_CONFIG_HOME/nitid/keys.conf) and the next-preset key.
#  A. nitid --keys: the defaults in keys.conf form.
#  B. A keys.conf with changes, an unbinding, a key moved from another action, and mistakes: the warnings and the
#     resulting --keys.
#  C. In the player: the new key does the action, the old key no longer does (--test-key presses keys by name).
#  D. next-preset (K) goes through the saved presets.
#  E. The help panel shows the keys in use (Nitid's own window image).
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
out=/tmp/nitid-v08-03
rm -rf "$out"; mkdir -p "$out/config/nitid"
export XDG_CONFIG_HOME="$out/config"
sintel="$media/sintel_trailer-1080p.mp4"
play_r() { timeout 60 "$nitid" "$sintel" --start 14 --no-audio --quit-after "$@" 2>&1; }

echo "### A. nitid --keys (defaults)"
echo '```'
"$nitid" --keys
echo '```'
echo
echo "### B. keys.conf with changes"
cat > "$out/config/nitid/keys.conf" <<'CONF'
# test keys
frame-gen = A          # was G
upscaler = U, V        # two keys
fullscreen = none      # unbound
next-preset = R        # R was reset-stats: moves
glow = Z               # unknown action
mute = Hyper           # unknown key
CONF
echo '```'
cat "$out/config/nitid/keys.conf"
echo "--- nitid --keys (warnings on stderr, then the lines that changed)"
"$nitid" --keys 2>&1 | grep -E '^keys:|^(frame-gen|upscaler|fullscreen|next-preset|reset-stats|mute) '
echo '```'
echo
echo "### C. The new key works, the old one doesn't (VFX frame gen on at start)"
echo
echo "| Pressed at 1 s | FrameGen at the end |"
echo "|---|---|"
for k in A G; do
  echo "| $k | $(play_r 4 --test-key 1:$k | grep -oP '^FrameGen: \K.*?(?= [0-9.]+ ms|  )' | head -1) |"
done
echo "| (nothing) | $(play_r 4 | grep -oP '^FrameGen: \K.*?(?= [0-9.]+ ms|  )' | head -1) |"
echo
echo "### D. next-preset (R in this keys.conf)"
echo
"$nitid_cli" presets save "A fast" --upscale fsr --frame-gen off >/dev/null 2>&1
"$nitid_cli" presets save "B film" --upscale ultra --adjust contrast=1.2 >/dev/null 2>&1
echo '```'
play_r 5 --test-key 1:R --test-key 2.5:R --test-key 4:R | grep -E '^Preset:|^(Upscale|Picture|FrameGen):' | sed 's/ [0-9.]* ms.*//'
echo '```'
echo
echo "### E. Help panel"
rm -f "$out"/help_*
timeout 60 "$nitid" "$sintel" --width 1920 --height 1080 --start 14 --no-audio --ui on --test-panel help --capture-at 15 \
  --capture-prefix "$out/help" >/dev/null 2>&1
ffmpeg -v error -y -i "$out/help_15.00s.ppm" -vf "crop=900:1000:510:40" "$here/help-panel.png" && echo "help-panel.png (Nitid's own window image)"
