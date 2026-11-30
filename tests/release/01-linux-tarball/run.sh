#!/usr/bin/env bash
# Release test 01: the Linux release tarball, built in Docker (Ubuntu 24.04, as in GitHub Actions), used the way
# a user would on this machine (Arch, NVIDIA GPU): extract to a temp folder, install the VFX and DLSS runtimes with
# nitid-setup-vfx / -dlss and the DLSS 5 DLL with nitid-setup-dlss5 (0.6+: the developer's installed copy, never committed;
# $DLSS5_DLL to use another), check info, play videos in the window, and compare its bench output with the developer
# build's (same code, bundled FFmpeg 9.1 vs the system's).
# Everything goes to /tmp (removed at the end); the build itself stays in the nitid-release-work Docker volume.
#   tests/release/01-linux-tarball/run.sh [--no-build]
set -euo pipefail
root=$(cd "$(dirname "$0")/../../.." && pwd)
media="$root/results/media"
dev_cli="$root/build/apps/nitid-cli/nitid-cli"
tmp=/tmp/nitid-release-test
rm -rf "$tmp"; mkdir -p "$tmp"
trap 'rm -rf "$tmp"' EXIT

if [ "${1:-}" != "--no-build" ]; then
  echo "### Build (Docker, Ubuntu 24.04)"
  echo '```'
  "$root/packaging/linux/docker-build.sh" "$root/out" 2>&1 | grep -E '^>> |tests passed|newest|bundled|check passed|smoke test passed|^/.* -> '
  echo '```'
fi
tarball=$(ls "$root"/out/nitid-*-linux-x86_64.tar.gz | sort -V | tail -1)  # version order: 0.10 after 0.9
(cd "$root/out" && sha256sum -c "$(basename "$tarball").sha256")
tar -xzf "$tarball" -C "$tmp"
app=$(ls -d "$tmp"/nitid-*-linux-x86_64)
# (the developer's installed DLSS 5 DLL, found before XDG_DATA_HOME points into the temp folder)
dlss5_dll="${DLSS5_DLL:-${XDG_DATA_HOME:-$HOME/.local/share}/nitid/dlss5/nvngx_dlssnr.dll}"
export XDG_DATA_HOME="$tmp/xdg"     # nitid-setup-vfx installs here instead of ~/.local/share
export XDG_CONFIG_HOME="$tmp/config"  # presets / keys (0.8+) here instead of ~/.config
unset LD_LIBRARY_PATH NITID_VFX_DIR NITID_DLSS_DIR NITID_DLSS_MODULE NITID_DLSS5_DLL NITID_DLSS5_HELPER_DIR NITID_PROTON

echo
echo "### Host libraries the binaries resolve (outside lib/)"
echo '```'
ldd "$app/bin/nitid" "$app/bin/nitid-cli" "$app/bin/nitid-qt" | grep '=>' | grep -v "$app" | awk '{print $1, $3}' | sort -u
echo '```'

echo
echo "### Before nitid-setup-vfx"
echo '```'
"$app/bin/nitid-cli" info 2>&1
echo '```'

echo
echo "### nitid-setup-vfx --yes"
echo '```'
"$app/bin/nitid-setup-vfx" --yes 2>&1 | grep -v '^#\|%'
"$app/bin/nitid-setup-vfx" --yes 2>&1 | tail -1     # second run: already installed
du -sh "$XDG_DATA_HOME/nitid/vfx"
echo '```'

echo
echo "### nitid-setup-dlss --yes (0.5+)"
echo '```'
"$app/bin/nitid-setup-dlss" --yes 2>&1 | grep -v '^#\|%\|^>>'
"$app/bin/nitid-setup-dlss" --yes 2>&1 | tail -1     # second run: already installed
du -sh "$XDG_DATA_HOME/nitid/dlss"
echo '```'

echo
echo "### nitid-setup-dlss5 (0.6+)"
echo '```'
ls "$app/lib/nitid/dlss5"
"$app/bin/nitid-setup-dlss5" "$dlss5_dll" 2>&1 | sed "s|$tmp|\$TMP|g"
"$app/bin/nitid-setup-dlss5" --status 2>&1 | sed "s|$tmp|\$TMP|g"
echo '```'

echo
echo "### After: info on the 4K AV1 file (bundled FFmpeg with NVDEC)"
echo '```'
"$app/bin/nitid-cli" info "$media/src_4k_av1.mkv" 2>&1
echo '```'

echo
echo "### Window playback, 6 s each (VSR HIGH + frame gen MEDIUM per refresh, on-screen controls, sound at 0.2)"
echo '```'
for f in lq_540p.mp4 src_4k_av1.mkv sintel_trailer-1080p.mp4; do
  echo "== $f"
  timeout 40 "$app/bin/nitid" "$media/$f" --quit-after 6 --volume 0.2 2>&1 | grep -E '^(Sound|Display|Upscale|FrameGen):' || true
done
echo "== sintel_trailer-1080p.mp4 --start 30 --upscale fsr (seek + FSR 1)"
timeout 40 "$app/bin/nitid" "$media/sintel_trailer-1080p.mp4" --start 30 --upscale fsr --quit-after 5 --volume 0.2 2>&1 \
  | grep -E 'seek to|^(Sound|Display|Upscale):' || true
echo "== sintel_trailer-1080p.mp4 --frame-gen high --compare (render-ahead pacing, compare view)"
timeout 40 "$app/bin/nitid" "$media/sintel_trailer-1080p.mp4" --frame-gen high --compare --quit-after 8 --volume 0.2 2>&1 \
  | grep -E "can't keep up|^(FrameGen|Display):" || true
if command -v gst-launch-1.0 >/dev/null && gst-inspect-1.0 pipewiresink >/dev/null 2>&1; then
  echo "== live input: synthetic test pattern through PipeWire (nothing from the desktop), low latency, 6 s"
  (timeout 15 gst-launch-1.0 -q videotestsrc pattern=ball is-live=true ! video/x-raw,format=BGRx,width=1280,height=720,framerate=60/1 \
     ! pipewiresink mode=provide stream-properties="props,node.name=nitid-release-test" >/dev/null 2>&1 &)
  sleep 2
  timeout 30 "$app/bin/nitid" --pipewire nitid-release-test --quit-after 6 2>&1 | grep -E '^(Display|Live):' || true
fi
echo "== lq_540p.mp4 --upscale dlss --frame-gen dlss (DLSS upscaling + DLSS frame generation, per refresh)"
timeout 40 "$app/bin/nitid" "$media/lq_540p.mp4" --upscale dlss --frame-gen dlss --quit-after 6 --volume 0.2 2>&1 \
  | grep -E '^(Display|Upscale|FrameGen|Motion):' || true
echo "== src_1080p.mp4 --upscale dlss --frame-gen dlss-lite --multiplier 4 (4K output in a 3840x2160 window)"
timeout 40 "$app/bin/nitid" "$media/src_1080p.mp4" --upscale dlss --frame-gen dlss-lite --multiplier 4 \
  --width 3840 --height 2160 --quit-after 6 --volume 0.2 2>&1 | grep -E '^(Display|Upscale|FrameGen|Motion):' || true
echo "== sintel_trailer-1080p.mp4 --enhance dlss5 --start 14 (DLSS 5 through the helper under Proton, VSR + frame gen)"
timeout 60 "$app/bin/nitid" "$media/sintel_trailer-1080p.mp4" --enhance dlss5 --start 14 --quit-after 8 --volume 0.2 2>&1 \
  | grep -E 'DLSS 5: (ready|starting)|^(Display|Upscale|Enhance|FrameGen):' | sed 's/^.*DLSS 5: /DLSS 5: /' || true
echo "== sintel_trailer-1080p.mp4, two DLSS 5 layers (0.7+: default + cinematic with a mix) --start 14"
timeout 60 "$app/bin/nitid" "$media/sintel_trailer-1080p.mp4" --enhance-layer default --enhance-layer style=cinematic,strength=0.5,colour=0 \
  --start 14 --quit-after 8 --volume 0.2 2>&1 | grep -E 'DLSS 5: ready|^(Display|Enhance|FrameGen):' | sed 's/^.*DLSS 5: /DLSS 5: /' || true
echo "  helper processes left: $(pgrep -fc nitid-dlss5-helper || true), /dev/shm files left: $(ls /dev/shm | grep -c '^nitid-dlss5-' || true)"
echo "== sintel_trailer-1080p.mp4 --record (0.8+: NVENC recording of the picture, the file's sound copied)"
timeout 60 "$app/bin/nitid" "$media/sintel_trailer-1080p.mp4" --start 14 --record "$tmp/rec.mkv" --quit-after 6 --volume 0.2 2>&1 \
  | grep -E '^Recording|^(Display|FrameGen):' | sed "s|$tmp|\$TMP|g" || true
echo "  file: $(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=codec_name,width,height,nb_read_packets -of csv=p=0 "$tmp/rec.mkv"), sound $(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name -of csv=p=0 "$tmp/rec.mkv")"
# The camera, without anyone at the computer: never sudo or a password prompt. It runs on a "Nitid Camera" device if
# one exists (any number; from F10 earlier this boot or a manual modprobe), otherwise it is skipped. The prompt itself
# (tests/v0.10/03, needs a person) only when the camera setup code changed since the last release.
cam_dev=""
for d in /sys/class/video4linux/video*; do
  [ -e "$d" ] && [ "$(cat "$d/name")" = "Nitid Camera" ] && [ -w "/dev/$(basename "$d")" ] && { cam_dev=/dev/$(basename "$d"); break; }
done
if [ -n "$cam_dev" ]; then
  echo "== nitid-cli camera (0.8+: virtual camera, v4l2loopback \"Nitid Camera\"), read by ffmpeg"
  "$app/bin/nitid-cli" camera "$media/sintel_trailer-1080p.mp4" --device "$cam_dev" --upscale off --seconds 6 >"$tmp/cam.log" 2>&1 &
  sleep 2.5; timeout 10 ffmpeg -v error -y -f v4l2 -i "$cam_dev" -t 2 -c:v ffv1 "$tmp/cam.mkv"; wait
  grep -E '^(Camera|Sent)' "$tmp/cam.log" | sed "s|$cam_dev|\$CAMERA|g"
  echo "  the app read: $(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=width,height,pix_fmt,nb_read_packets -of csv=p=0 "$tmp/cam.mkv")"
else
  echo "== nitid-cli camera: skipped (no \"Nitid Camera\" device loaded; the release test never asks for a password)"
fi
last_tag=$(git -C "$root" describe --tags --abbrev=0 --match 'v*' HEAD^ 2>/dev/null || true)
# The setup's own files (any change), and the camera lines of the player and the apps' camera buttons.
cam_changed=$( { git -C "$root" diff --name-only "$last_tag" HEAD -- apps/core/src/camera_setup.cpp apps/core/src/camera_setup.hpp
  git -C "$root" diff --name-only -G '[Cc]amera' "$last_tag" HEAD -- apps/core/src/player.cpp apps/core/src/player.hpp \
    apps/nitid/src/ui/player_ui.cpp apps/nitid/src/app.cpp apps/nitid-qt/src/bridge.cpp apps/nitid-qt/qml/SettingsPanel.qml \
    libnitid/src/output/v4l2_camera.cpp; } 2>/dev/null | sort -u | tr '\n' ' ')
if [ -z "$last_tag" ]; then
  echo "== camera setup (password prompt): no earlier tag to compare with"
elif [ -z "$cam_changed" ]; then
  echo "== camera setup (password prompt): unchanged since $last_tag, no prompt test needed"
else
  echo "== camera setup (password prompt): CHANGED since $last_tag ($cam_changed): run tests/v0.10/03-camera-setup (needs a person at the computer)"
fi
if [ -f "$media/subtitle-tests/sintel_subs.mkv" ]; then
  echo "== subtitles (0.11+): the MKV's ASS track (own fonts, a sign at the top) at 6 s, bundled libass vs the developer build's"
  for b in release dev; do
    bin=$([ $b = release ] && echo "$app/bin/nitid" || echo "$root/build/apps/nitid/nitid")
    timeout 60 "$bin" "$media/subtitle-tests/sintel_subs.mkv" --sub-track 2 --width 1280 --height 720 --no-audio --frame-gen off \
      --upscale off --capture-at 6.0 --capture-prefix "$tmp/sub_$b" > "$tmp/sub_$b.log" 2>&1
  done
  grep -E '^Subtitles: [A-Z]' "$tmp/sub_release.log" | head -1
  python3 - "$tmp/sub_release_6.00s.ppm" "$tmp/sub_dev_6.00s.ppm" <<'PY'
import sys
import numpy as np
from PIL import Image
a, b = (np.asarray(Image.open(p).convert("RGB")).astype(int)[60:] for p in sys.argv[1:3])  # below nitid's notices
d = np.abs(a - b).sum(axis=2)
print("  pictures: identical (bit for bit)" if not d.any() else f"  pictures differ in {int((d > 0).sum())} px (max {d.max()})")
PY
  "$app/bin/nitid-cli" export "$media/subtitle-tests/sintel_subs.mkv" -o "$tmp/subexp.mkv" --sub-track 2 --start 4 --duration 2 \
    --upscale off --frame-gen off 2>&1 | grep -E '^Subtitles|\| Video'
fi
echo "== presets (0.8+): save with nitid-cli, start the player with it"
"$app/bin/nitid-cli" presets save Rel --upscale fsr --frame-gen off --adjust contrast=1.1 2>&1 | sed "s|$tmp|\$TMP|g"
timeout 40 "$app/bin/nitid" "$media/lq_540p.mp4" --preset Rel --quit-after 3 2>&1 | grep -E '^(Upscale|Picture|FrameGen):' || true
echo "== no file (open screen), 3 s"
timeout 40 "$app/bin/nitid" --quit-after 3 >/dev/null 2>&1 && echo "ran, exit 0"
echo '```'

echo
echo "### nitid-qt from the tarball (0.10+: bundled Qt, Wayland session)"
echo '```'
echo "Qt from: $(ldd "$app/bin/nitid-qt" | grep -oE 'libQt6Quick\.so\.6 => [^ ]+' | sed "s|$app|\$APP|")"
echo "== sintel_trailer-1080p.mp4, VSR + frame gen per refresh, sound, controls + settings panel, 8 s"
QT_FORCE_STDERR_LOGGING=1 timeout 60 "$app/bin/nitid-qt" "$media/sintel_trailer-1080p.mp4" --start 14 --quit-after 8 --volume 0.2 \
  --ui on --test-panel settings >"$tmp/qt1.log" 2>&1; echo "exit $?"
grep -E '^(Sound|Display|Upscale|FrameGen):' "$tmp/qt1.log" || true
echo "  Qt warnings: $(grep -cE '^qrc:|^qml:|QQmlApplication|qt\.[a-z.]+:' "$tmp/qt1.log" || true)"
echo "== two DLSS 5 layers, recording, 8 s"
timeout 60 "$app/bin/nitid-qt" "$media/sintel_trailer-1080p.mp4" --enhance-layer default --enhance-layer style=cinematic --start 14 \
  --record "$tmp/qtrec.mkv" --quit-after 8 --volume 0.2 2>&1 | grep -E 'DLSS 5: ready|^Recording|^(Display|Enhance):' | sed "s|$tmp|\$TMP|g; s/^.*DLSS 5: /DLSS 5: /" || true
echo "  file: $(ffprobe -v error -select_streams v:0 -count_packets -show_entries stream=codec_name,width,height,nb_read_packets -of csv=p=0 "$tmp/qtrec.mkv"), sound $(ffprobe -v error -select_streams a:0 -show_entries stream=codec_name -of csv=p=0 "$tmp/qtrec.mkv")"
echo "  helper processes left: $(pgrep -fc '[n]itid-dlss5-helper' || true)"
echo "== the picture: tarball nitid-qt vs tarball nitid (frame gen off, 540p VSR to 1280x720, at 3.5 s)"
for b in nitid nitid-qt; do
  timeout 60 "$app/bin/$b" "$media/lq_540p.mp4" --width 1280 --height 720 --no-audio --frame-gen off --capture-at 3.5 \
    --capture-prefix "$tmp/pic-$b" >/dev/null 2>&1
done
cmp -s "$tmp/pic-nitid_3.50s.ppm" "$tmp/pic-nitid-qt_3.50s.ppm" && echo "identical (bit for bit)" || echo "DIFFERENT"
echo "== no file (open screen), 3 s"
timeout 40 "$app/bin/nitid-qt" --quit-after 3 >/dev/null 2>&1 && echo "ran, exit 0"
echo '```'

echo
echo "### Release build vs developer build: same bench output?"
echo "540p -> 1080p, first 96 output frames, lossless: (1) VSR HIGH + frame gen MEDIUM 2x, (2) FSR 1 + seek to 4 s,"
echo "(3) DLSS + DLSS frame generation 4x (0.5+), (4) VSR HIGH + DLSS 5 (0.6+), (5) two DLSS 5 layers with a mix (0.7+),"
echo "(6) VSR HIGH + picture adjustments (0.8+)."
echo '```'
for job in "vsr --frame-gen medium --multiplier 2" "fsr --upscale fsr --start 4" "dlss --upscale dlss --frame-gen dlss --multiplier 4" \
           "dlss5 --enhance dlss5 --start 14" "dlss5x2 --enhance-layer default --enhance-layer style=cinematic,strength=0.5,colour=0 --start 14" \
           "adjust --adjust aa=fxaa,sharpen=0.4,contrast=1.1,temperature=0.2"; do
  read -r name args <<<"$job"
  for b in release dev; do
    cli=$([ $b = release ] && echo "$app/bin/nitid-cli" || echo "$dev_cli")
    f="$media/lq_540p.mp4"; [[ $name = dlss5* ]] && f="$media/sintel_trailer-1080p.mp4"
    # (the developer build gets the DLL through NITID_DLSS5_DLL; the release build from nitid-setup-dlss5)
    # shellcheck disable=SC2086
    NITID_DLSS5_DLL=$([ $b = dev ] && echo "$dlss5_dll") "$cli" bench "$f" --size 1920x1080 $args --frames 96 --lossless \
      -o "$tmp/${name}_$b.mkv" >/dev/null 2>&1
  done
  for b in release dev; do
    ffmpeg -hide_banner -loglevel error -nostdin -i "$tmp/${name}_$b.mkv" -map 0:v -f framemd5 - | grep -v '^#' | md5sum | sed "s/-/$name $b frames/"
  done
done
echo '```'

echo
echo "### Release build vs developer build: export (0.8+, NVENC HEVC, sintel 14-18 s, VSR to 2560x1440)"
echo '```'
for b in release dev; do
  cli=$([ $b = release ] && echo "$app/bin/nitid-cli" || echo "$dev_cli")
  "$cli" export "$media/sintel_trailer-1080p.mp4" -o "$tmp/export_$b.mkv" --size 2560x1440 --start 14 --duration 4 -q 2>/dev/null \
    | grep -E 'Video|Sound|Time' | sed "s/^/$b: /"
  ffmpeg -hide_banner -loglevel error -nostdin -i "$tmp/export_$b.mkv" -map 0:v -f framemd5 - | grep -v '^#' | md5sum | sed "s/-/export $b frames/"
done
echo '```'

echo
echo "### nitid-setup-vfx / nitid-setup-dlss / nitid-setup-dlss5 --uninstall"
echo '```'
"$app/bin/nitid-setup-vfx" --uninstall
"$app/bin/nitid-setup-dlss" --uninstall
"$app/bin/nitid-setup-dlss5" --uninstall
echo '```'
