#!/usr/bin/env bash
# Checks what a release folder needs from the host: every shared library a binary or bundled library links must
# be bundled in lib/ or be on the allow-list below (things every desktop Linux with an NVIDIA driver has).
# Also prints the newest glibc / libstdc++ symbol versions used, i.e. the oldest distro it runs on.
#
#   packaging/linux/check-deps.sh <release folder>
set -euo pipefail

stage=${1:?usage: check-deps.sh <release folder>}
[ -d "$stage/bin" ] && [ -d "$stage/lib" ] || { echo "$stage is not a release folder (no bin/ and lib/)" >&2; exit 1; }

allowed=(
  linux-vdso.so.1 ld-linux-x86-64.so.2 libc.so.6 libm.so.6 libpthread.so.0 libdl.so.2 librt.so.1
  libmvec.so.1       # glibc's vector maths (x86_64 glibc always has it; SoundTouch, built with -Ofast, uses it)
  libstdc++.so.6 libgcc_s.so.1
  libz.so.1          # zlib
  libvulkan.so.1     # Vulkan loader (vulkan-icd-loader / libvulkan1)
  libcuda.so.1       # NVIDIA driver
  # Qt (nitid-qt): fonts, keyboard, Wayland windows
  libfontconfig.so.1 libfreetype.so.6 libxkbcommon.so.0 libwayland-client.so.0 libwayland-cursor.so.0
  # Qt's X11 platform plugin only (X11 sessions; Wayland sessions don't load it)
  libxcb.so.1 libxcb-cursor.so.0 libxcb-icccm.so.4 libxcb-image.so.0 libxcb-keysyms.so.1 libxcb-randr.so.0
  libxcb-render-util.so.0 libxcb-render.so.0 libxcb-shape.so.0 libxcb-shm.so.0 libxcb-sync.so.1 libxcb-xfixes.so.0
  libxcb-xkb.so.1 libxcb-xinput.so.0 libxcb-xinerama.so.0 libxcb-util.so.1 libxkbcommon-x11.so.0 libX11-xcb.so.1 libX11.so.6
)

fail=0
elves=()
while IFS= read -r f; do
  file -L "$f" | grep -q ELF && elves+=("$f")
done < <(find "$stage/bin" "$stage/lib" \( -type f -o -type l \) \( -path "$stage/bin/*" -o -name '*.so*' \) | sort)
for f in "${elves[@]}"; do
  for lib in $(readelf -d "$f" | sed -nE 's/.*\(NEEDED\).*\[(.*)\]/\1/p'); do
    [ -e "$stage/lib/$lib" ] && continue
    if [[ " ${allowed[*]} " != *" $lib "* ]]; then
      echo "NOT ALLOWED: ${f#$stage/} needs $lib (bundle it or add it to the allow-list)"
      fail=1
    fi
  done
  # RPATH: none, or relative to the file ($ORIGIN...) and pointing at lib/ (Qt's plugins: $ORIGIN/../../..)
  rp=$(readelf -d "$f" | sed -nE 's/.*\((RUNPATH|RPATH)\).*\[(.*)\]/\2/p')
  if [ -n "$rp" ]; then
    ok=0
    IFS=: read -ra parts <<<"$rp"
    for part in "${parts[@]}"; do
      [[ "$part" == '$ORIGIN'* ]] || continue
      d=$(realpath -m "$(dirname "$f")${part#\$ORIGIN}")
      [ "$d" = "$(realpath -m "$stage/lib")" ] || [ "$d" = "$(realpath -m "$(dirname "$f")")" ] && ok=1
    done
    [ "$ok" = 1 ] || { echo "BAD RPATH: ${f#$stage/} has '$rp'"; fail=1; }
  fi
done

newest() { objdump -T "${elves[@]}" 2>/dev/null | grep -oE "$1_[0-9.]+" | sort -uV | tail -1; }
echo "host libraries used: $(for f in "${elves[@]}"; do readelf -d "$f" | sed -nE 's/.*\(NEEDED\).*\[(.*)\]/\1/p'; done | sort -u | while read -r l; do [ -e "$stage/lib/$l" ] || printf '%s ' "$l"; done)"
echo "newest symbol versions: $(newest GLIBC) $(newest GLIBCXX) $(newest CXXABI)"
echo "bundled: $(cd "$stage/lib" && ls -p | grep -v / | tr '\n' ' ')"
[ -d "$stage/lib/qt6" ] && echo "Qt plugins: $(cd "$stage/lib/qt6/plugins" && find . -name '*.so' | sed 's|^\./||' | sort | tr '\n' ' ')"
[ "$fail" = 0 ] && echo "dependency check passed" || { echo "dependency check FAILED"; exit 1; }
