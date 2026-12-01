#!/usr/bin/env bash
# Builds Nitid from source in Arch Linux (Docker), against Arch's own packages: the check that Nitid compiles with
# the newest compiler and libraries. GitHub Actions runs this same script (.github/workflows/build-arch.yml).
#
#   packaging/arch/docker-build.sh [--update] [--image-only]
#
# The image (nitid-build:arch) is built once and kept; it is rebuilt when install-build-deps.sh or the Dockerfile
# change, or with --update (Arch's latest packages). Sources are mounted read-only; the build lives in the Docker
# volume nitid-arch-work (repeated builds are quick). Remove it with: docker volume rm nitid-arch-work
set -euo pipefail

here=$(cd "$(dirname "$0")" && pwd)
repo=$(cd "$here/../.." && pwd)
image=nitid-build:arch

deps_hash=$(sha256sum "$here/install-build-deps.sh" "$here/Dockerfile" | sha256sum | cut -c1-16)
update=0 image_only=0
for arg in "$@"; do
  case "$arg" in
    --update) update=1 ;;
    --image-only) image_only=1 ;;  # only make sure the image exists (the AUR package build uses it)
    *) echo "unknown option: $arg" >&2; exit 2 ;;
  esac
done
if [ "$update" = 1 ]; then
  docker build --pull --no-cache --label "nitid.deps=$deps_hash" -t "$image" "$here"
elif [ "$(docker image inspect -f '{{ index .Config.Labels "nitid.deps" }}' "$image" 2>/dev/null)" != "$deps_hash" ]; then
  docker build --pull --label "nitid.deps=$deps_hash" -t "$image" "$here"
fi
echo ">> image $image: $(docker image inspect -f '{{.Created}}' "$image" | cut -c1-10), Arch packages as of then"

[ "$image_only" = 1 ] && exit 0

docker run --rm \
  -v "$repo:/src:ro" \
  -v nitid-arch-work:/work \
  "$image" /src/packaging/arch/build-source.sh /work
