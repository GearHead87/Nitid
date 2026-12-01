#!/usr/bin/env bash
# Publishes the AUR packages: pushes each one's PKGBUILD and .SRCINFO (made by build-packages.sh, checked by
# install-test.sh) to its AUR repository. The release workflow runs it after the GitHub release; it can also run by
# hand. A package whose recipe is unchanged is skipped. If the version is the same as on the AUR but the recipe
# changed (a packaging fix), pkgrel goes up by one, so users get the fix.
#
#   packaging/arch/aur/publish.sh <packages dir> [--dry-run]
#
# Needs SSH access to aur@aur.archlinux.org: the key of the AUR account (CI: the AUR_SSH_PRIVATE_KEY secret, in
# $AUR_SSH_KEY_FILE), and git. AUR's host key is checked against the fingerprint the AUR publishes.
set -euo pipefail

pkgs=$(realpath "${1:?usage: publish.sh <packages dir> [--dry-run]}")
dry=0
[ "${2:-}" = "--dry-run" ] && dry=1
AUR_ED25519=SHA256:RFzBCUItH9LZS0cKB5UE6ceAYhBD5C8GeOBip8Z11+4   # https://aur.archlinux.org (bottom of the page)

tmp=$(mktemp -d)
trap 'rm -rf "$tmp"' EXIT
ssh-keyscan -t ed25519 aur.archlinux.org 2>/dev/null > "$tmp/known_hosts"
[ "$(ssh-keygen -lf "$tmp/known_hosts" | awk '{print $2}')" = "$AUR_ED25519" ] \
  || { echo "aur.archlinux.org's host key doesn't match the published fingerprint" >&2; exit 1; }
ssh_cmd="ssh -o UserKnownHostsFile=$tmp/known_hosts -o StrictHostKeyChecking=yes"
[ -n "${AUR_SSH_KEY_FILE:-}" ] && ssh_cmd+=" -i $AUR_SSH_KEY_FILE -o IdentitiesOnly=yes"
export GIT_SSH_COMMAND="$ssh_cmd"

srcinfo() { sed -nE "s/^\t$1 = (.*)/\1/p" "$2" | head -1; }  # srcinfo <key> <.SRCINFO>

# The runtimes first: the others depend on nitid-vfx-runtime
for p in nitid-vfx-runtime nitid-dlss-runtime nitid nitid-bin; do
  [ -f "$pkgs/$p/PKGBUILD" ] || { echo "$p: not built" >&2; exit 1; }
  d="$tmp/$p"
  git clone -q "ssh://aur@aur.archlinux.org/$p.git" "$d" 2>/dev/null
  cp "$pkgs/$p/PKGBUILD" "$pkgs/$p/.SRCINFO" "$tmp/"
  ver=$(srcinfo pkgver "$tmp/.SRCINFO")
  rel=$(srcinfo pkgrel "$tmp/.SRCINFO")
  if [ -f "$d/.SRCINFO" ] && [ "$(srcinfo pkgver "$d/.SRCINFO")" = "$ver" ]; then
    aur_rel=$(srcinfo pkgrel "$d/.SRCINFO")
    if diff -q <(grep -v '^pkgrel=' "$d/PKGBUILD") <(grep -v '^pkgrel=' "$tmp/PKGBUILD") >/dev/null; then
      rel=$aur_rel                                   # same recipe: keep the AUR's pkgrel (nothing to publish)
    elif [ "$rel" -le "$aur_rel" ]; then
      rel=$((aur_rel + 1))                           # packaging fix for the same version
    fi
    sed -i -E "s/^pkgrel=.*/pkgrel=$rel/" "$tmp/PKGBUILD"
    sed -i -E "s/^\tpkgrel = .*/\tpkgrel = $rel/" "$tmp/.SRCINFO"
  fi
  cp "$tmp/PKGBUILD" "$tmp/.SRCINFO" "$d/"
  git -C "$d" add PKGBUILD .SRCINFO
  if git -C "$d" diff --cached --quiet; then
    echo "$p $ver-$rel: unchanged"
    continue
  fi
  git -C "$d" -c user.name=GearHead87 -c user.email=57955583+GearHead87@users.noreply.github.com \
    -c commit.gpgsign=false commit -q -m "$p $ver-$rel"
  if [ "$dry" = 1 ]; then
    echo "$p $ver-$rel: would publish"; git -C "$d" show --stat --format='  %s' HEAD | sed 's/^/  /'
  else
    git -C "$d" push -q origin HEAD:master
    echo "$p $ver-$rel: published (https://aur.archlinux.org/packages/$p)"
  fi
done
