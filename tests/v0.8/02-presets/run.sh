#!/usr/bin/env bash
# 0.8 step 2: presets (named settings in $XDG_CONFIG_HOME/nitid/presets) and the shared settings options.
#  A. The options moved into one shared piece (apps/common/settings_options.hpp): the release test's bench jobs still
#     give the same frames as 0.7.0.
#  B. nitid-cli presets save / list / show / delete (temporary XDG_CONFIG_HOME).
#  C. --preset gives the same frames as the same options given directly; an option given with it changes only that.
#  D. The player starts with a preset (its report) and shows the presets in the settings panel; errors.
set -uo pipefail
source "$(dirname "$0")/../common.sh"
here="$(cd "$(dirname "$0")" && pwd)"
out=/tmp/nitid-v08-02
rm -rf "$out"; mkdir -p "$out/config"
export XDG_CONFIG_HOME="$out/config"
lq="$media/lq_540p.mp4" sintel="$media/sintel_trailer-1080p.mp4"
cli() { "$nitid_cli" "$@" 2>/dev/null; }
fhash() { ffmpeg -hide_banner -loglevel error -nostdin -i "$1" -map 0:v -f framemd5 - | grep -v '^#' | md5sum | cut -c1-8; }

echo "### A. Same frames as 0.7.0 (release test jobs, 540p -> 1080p, 96 frames, lossless)"
echo
echo "| Job | 0.7.0 | now | |"
echo "|---|---|---|---|"
for job in "vsr|dda7f1d3|$lq|--frame-gen medium --multiplier 2" "fsr|02dbacfa|$lq|--upscale fsr --start 4" \
           "dlss|6e633958|$lq|--upscale dlss --frame-gen dlss --multiplier 4" "dlss5|377f50d1|$sintel|--enhance dlss5 --start 14" \
           "dlss5x2|006ac2a7|$sintel|--enhance-layer default --enhance-layer style=cinematic,strength=0.5,colour=0 --start 14"; do
  IFS='|' read -r name want f args <<<"$job"
  # shellcheck disable=SC2086
  cli bench "$f" --size 1920x1080 $args --frames 96 --lossless -o "$out/a_$name.mkv" >/dev/null
  got=$(fhash "$out/a_$name.mkv")
  echo "| $name | $want | $got | $([ "$got" = "$want" ] && echo identical || echo DIFFERENT) |"
done
echo

echo "### B. nitid-cli presets"
echo
echo '```'
cli presets
cli presets save "Film look" --upscale ultra --frame-gen high --adjust contrast=1.2,saturation=0.9,temperature=0.2 --enhance-layer style=cinematic,intensity=0.7
cli presets save Fast --upscale fsr --frame-gen low --multiplier 2
cli presets list
echo "--- show \"Film look\""
cli presets show "Film look"
echo "--- the file ($XDG_CONFIG_HOME/nitid/presets/Film look.preset), first line"
head -1 "$XDG_CONFIG_HOME/nitid/presets/Film look.preset"
cli presets delete Fast
cli presets list
echo "--- errors"
"$nitid_cli" presets show Nope 2>&1; echo "exit $?"
"$nitid_cli" presets save "a/b" 2>&1; echo "exit $?"
echo '```'
echo

echo "### C. --preset = the same options (sintel 1080p from 0:14, 24 frames, lossless)"
echo
cli presets save Test --upscale off --frame-gen off --adjust aa=fxaa,sharpen=0.3,contrast=1.2 >/dev/null
cli bench "$sintel" --upscale off --frame-gen off --adjust aa=fxaa,sharpen=0.3,contrast=1.2 --start 14 --frames 24 --lossless -o "$out/c_opts.mkv" >/dev/null
cli bench "$sintel" --preset Test --start 14 --frames 24 --lossless -o "$out/c_preset.mkv" >/dev/null
cli bench "$sintel" --preset Test --adjust aa=fxaa,sharpen=0.3,contrast=1.2,saturation=0 --start 14 --frames 24 --lossless -o "$out/c_over.mkv" >/dev/null
cli bench "$sintel" --upscale off --frame-gen off --adjust aa=fxaa,sharpen=0.3,contrast=1.2,saturation=0 --start 14 --frames 24 --lossless -o "$out/c_over_opts.mkv" >/dev/null
echo "| | frames |"
echo "|---|---|"
echo "| options | $(fhash "$out/c_opts.mkv") |"
echo "| --preset Test | $(fhash "$out/c_preset.mkv") ($([ "$(fhash "$out/c_preset.mkv")" = "$(fhash "$out/c_opts.mkv")" ] && echo identical || echo DIFFERENT)) |"
echo "| --preset Test --adjust ...,saturation=0 | $(fhash "$out/c_over.mkv") (same as those options directly: $([ "$(fhash "$out/c_over.mkv")" = "$(fhash "$out/c_over_opts.mkv")" ] && echo yes || echo NO)) |"
echo

echo "### D. The player"
echo
echo '```'
timeout 60 "$nitid" "$sintel" --preset "Film look" --start 14 --quit-after 4 --no-audio 2>&1 | grep -E '^(Upscale|Enhance|Picture|FrameGen):' | sed 's/ [0-9.]* ms.*//'
echo "--- --preset Nope"
"$nitid" "$sintel" --preset Nope 2>&1 | tail -1; echo "exit $?"
echo '```'
rm -f /tmp/nitid-v08-02-panel_*
timeout 60 "$nitid" "$sintel" --width 1920 --height 1080 --start 14 --no-audio --ui on --test-panel settings --capture-at 15 \
  --capture-prefix /tmp/nitid-v08-02-panel >/dev/null 2>&1
ffmpeg -v error -y -i /tmp/nitid-v08-02-panel_15.00s.ppm -vf "crop=820:300:1100:0" "$here/panel-presets.png" && \
  echo "Settings panel, top (Nitid's own window image): panel-presets.png"
