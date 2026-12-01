#!/usr/bin/env bash
# Builds the four AUR packages and checks them with namcap. Runs as root in the nitid-build:arch image (it has
# every build dependency); makepkg itself runs as a normal user. Used by test.sh and the release workflow.
#
#   build-packages.sh <nitid version> <work dir> <out dir>
#
# Optional local files (before the release exists): /in/source.tar.gz (a source archive like GitHub's, top folder
# Nitid-<version>) and /in/tarball.tar.gz (a release tarball). Without them the sources are downloaded.
# Out: <out dir>/<package>/{PKGBUILD,.SRCINFO,*.pkg.tar.zst,namcap.txt}
set -euo pipefail

version=${1:?version}
work=${2:?work dir}
out=${3:?out dir}
src=$(cd "$(dirname "$0")" && pwd)   # packaging/arch/aur (read-only is fine)

# The output belongs to the caller, also when a build fails
trap '[ -n "${HOST_UID:-}" ] && chown -R "$HOST_UID:${HOST_GID:-$HOST_UID}" "$out" || true' EXIT
id builder >/dev/null 2>&1 || useradd -m builder
rm -rf "$work" && mkdir -p "$work" "$out" "$work.sources"
# Downloads are kept between runs (the VFX runtime is 450 MB); the file names carry versions / commits
export SRCDEST="$work.sources"
for p in nitid-vfx-runtime nitid-dlss-runtime nitid-bin nitid; do cp -r "$src/$p" "$work/"; done
[ -f /in/source.tar.gz ] && cp /in/source.tar.gz "$work/nitid/nitid-$version.tar.gz"
[ -f /in/tarball.tar.gz ] && cp /in/tarball.tar.gz "$work/nitid-bin/nitid-$version-linux-x86_64.tar.gz"
chown -R builder: "$work" "$work.sources"

for p in nitid-vfx-runtime nitid-dlss-runtime nitid-bin nitid; do
  echo ">> $p"
  # -d: nitid-vfx-runtime (a dependency) is an AUR package, not in the image; everything else is
  su builder -c "export SRCDEST='$SRCDEST'; cd '$work/$p' && '$src/update.sh' . '$version' && makepkg -f -d --noconfirm" 2>&1 \
    | tr '\r' '\n' | grep -vE '^ *([0-9]|%|Dload)|^\s+-> (Downloading|Found|Extracting)|^\s*$' \
    || { echo "$p failed" >&2; exit 1; }
  mkdir -p "$out/$p"
  cp "$work/$p/PKGBUILD" "$work/$p/.SRCINFO" "$out/$p/"
  cp "$work/$p"/*.pkg.tar.zst "$out/$p/"
  { namcap "$work/$p/PKGBUILD"; for f in "$work/$p"/*.pkg.tar.zst; do namcap "$f"; done; } > "$out/$p/namcap.txt" 2>&1 || true
  echo "   namcap: $(grep -c ' E: ' "$out/$p/namcap.txt" || true) errors, $(grep -c ' W: ' "$out/$p/namcap.txt" || true) warnings"
done
echo ">> packages built"
