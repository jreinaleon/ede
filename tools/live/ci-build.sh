#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# The live image inside a disposable, privileged Debian sid container, as root: what
# .github/workflows/live-iso.yml runs. It installs into the container's /opt/ede, so do not
# run it on a real system (build-iso.sh is the one for that).
#
# Usage: tools/live/ci-build.sh WORKDIR [MIRROR]
# Result: WORKDIR/live/ede-live-amd64.iso and its .sha256.
# Environment: EDE_LIVE_VARIANT=dev builds the developer image (ede-live-dev-amd64.iso).
set -euo pipefail

meta=$(cd "$(dirname "$0")/../.." && pwd)
work=$(mkdir -p "${1:?where to build}" && cd "$1" && pwd)
mirror=${2:-http://deb.debian.org/debian}
export DEBIAN_FRONTEND=noninteractive

apt-get update -qq
# shellcheck disable=SC2046
apt-get install -y -qq $(grep -hvE '^\s*(#|$)' "$meta/tools/deps-build.txt") live-build ca-certificates curl sudo

variant=()
[ "${EDE_LIVE_VARIANT:-}" != dev ] || variant=(--dev)

# the tree belongs to the user outside the container; the version numbers come from git
# the whole system, not the user: make-deb.sh changes HOME while it builds
git config --system --add safe.directory '*'
# tools/components.sh finds the tree from the current directory
cd "$meta"
# there are no user namespaces in a container: straight into /opt/ede
BUILD_DIR="$work/build-deb" "$meta/tools/make-deb.sh" --no-namespace --src "$work" --out "$work/deb"
"$meta/tools/live/build-iso.sh" "${variant[@]}" --deb "$(find "$work/deb" -name 'ede_*.deb' | head -n 1)" \
  --work "$work/live" --mirror "$mirror"
