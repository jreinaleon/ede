#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Build the EDE live image (CD or USB stick), on Debian sid. It makes the .deb with
# tools/make-deb.sh (web browser included) and puts it on a Debian sid live system with
# live-build. Run it as your user: it calls sudo where root is needed. See README.md.
#
# Usage: tools/live/build-iso.sh [--deps] [--deb FILE] [--work DIR] [--mirror URL]
#   --deps        install what the build needs with apt first
#   --deb FILE    use this ede_*.deb instead of building one
#   --work DIR    where to build (default: build-live next to the repository)
#   --mirror URL  Debian mirror (default: http://deb.debian.org/debian)
#
# Result: DIR/ede-live-amd64.iso and its .sha256. Needs about 20 GB free in DIR.
# Environment: EDE_LIVE_MIN_GB (free space asked for, default 20), EDE_LIVE_APPEND (more
# kernel parameters).
set -euo pipefail

live=$(cd "$(dirname "$0")" && pwd)
meta=$(cd "$live/../.." && pwd)
work=$(dirname "$meta")/build-live
mirror=http://deb.debian.org/debian
deb=
deps=0

while [ $# -gt 0 ]; do
  case $1 in
    --deps) deps=1 ;;
    --deb) deb=$(realpath "$2"); shift ;;
    --work) work=$(realpath -m "$2"); shift ;;
    --mirror) mirror=$2; shift ;;
    -h|--help) sed -n '4,15p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done

die() { echo "build-iso.sh: $*" >&2; exit 1; }
SUDO=
[ "$(id -u)" = 0 ] || SUDO=sudo

if [ "$deps" = 1 ]; then
  $SUDO apt-get update
  $SUDO apt-get install -y live-build
fi
command -v lb >/dev/null || die "live-build is missing (use --deps)"

mkdir -p "$work/deb" "$work/tree"
min=${EDE_LIVE_MIN_GB:-20}
free=$(df -Pk "$work" | awk 'NR==2 { print int($4 / 1048576) }')
[ "$free" -ge "$min" ] || die "only $free GB free in $work, $min are needed (--work, or EDE_LIVE_MIN_GB)"

# ------------------------------------------------------------ the package
if [ -z "$deb" ]; then
  rm -f "$work"/deb/*.deb
  args=(--out "$work/deb")
  [ "$deps" = 0 ] || args+=(--deps)
  # tools/components.sh finds the tree from the current directory
  (cd "$meta" && "$meta/tools/make-deb.sh" "${args[@]}")
  deb=$(find "$work/deb" -maxdepth 1 -name 'ede_*.deb' | head -n 1)
fi
[ -f "$deb" ] || die "no .deb"

# ------------------------------------------------------------ the live system
tree=$work/tree
cd "$tree"
# an interrupted build can leave /dev or /proc mounted below the tree: never delete over them
mounted=$(findmnt -rno TARGET)
if grep -q "^$tree/" <<<"$mounted"; then
  die "something is still mounted below $tree (see: findmnt | grep $tree); unmount it first"
fi
# removes the previous system but keeps the downloaded packages (cache/)
[ ! -d config ] || $SUDO lb clean
$SUDO rm -rf config auto

append="boot=live components username=ede user-fullname=EDE hostname=ede-live"
append+=" locales=es_ES.UTF-8 keyboard-layouts=es timezone=Europe/Madrid"
append+=" ${EDE_LIVE_APPEND:-}"

$SUDO lb config noauto \
  --mode debian --distribution sid --architectures amd64 --linux-flavours amd64 \
  --archive-areas "main contrib non-free-firmware" \
  --mirror-bootstrap "$mirror" --mirror-chroot "$mirror" \
  --security false --updates false --backports false \
  --apt-recommends true --firmware-chroot false --firmware-binary false \
  --binary-images iso-hybrid --debian-installer none --memtest none \
  --iso-volume EDE_LIVE --iso-application "EDE Desktop live" \
  --bootappend-live "$append" \
  --bootappend-live-failsafe "$append memtest noapic noapm nodma nomce nosmp nosplash vga=788"

# what EDE uses at run time is declared once, in tools/deps-runtime.txt
{
  echo ede
  grep -hvE '^\s*(#|$)' "$meta/tools/deps-runtime.txt" "$live/packages.list"
} | $SUDO tee config/package-lists/ede.list.chroot >/dev/null
$SUDO cp "$deb" config/packages.chroot/
$SUDO mkdir -p config/includes.chroot_after_packages config/hooks/normal
$SUDO cp -r --no-preserve=ownership "$live/includes/." config/includes.chroot_after_packages/
$SUDO install -m 755 "$live"/hooks/*.hook.chroot config/hooks/normal/

$SUDO lb build 2>&1 | tee "$work/build.log"

iso=$(find "$tree" -maxdepth 1 -name '*.iso' | head -n 1)
[ -n "$iso" ] || die "no ISO was made; see $work/build.log"
$SUDO mv "$iso" "$work/ede-live-amd64.iso"
$SUDO chown "$(id -u):$(id -g)" "$work/ede-live-amd64.iso"
(cd "$work" && sha256sum ede-live-amd64.iso > ede-live-amd64.iso.sha256)
echo ">>> $work/ede-live-amd64.iso"
