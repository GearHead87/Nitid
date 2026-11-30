#!/usr/bin/env bash
# Regenerates the committed SPIR-V (*.spv.inc) from the GLSL here. Needs glslc (Arch: shaderc).
set -euo pipefail
cd "$(dirname "$0")"
for s in subtitle.vert subtitle.frag; do
  glslc --target-env=vulkan1.3 -O -mfmt=c -o "$s.spv.inc" "$s"
done
