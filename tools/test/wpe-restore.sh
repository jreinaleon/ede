#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Puts the WPE WebKit saved in the branch claude/wpe-binary into the chroot of env.sh
# (/usr/local), with the packages it needs. Run outside, as root, in a clone of ede.
#   tools/test/wpe-restore.sh [ROOT]
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-/opt/stonking}
branch=claude/wpe-binary
git -C "$here" fetch -q --depth 1 origin "$branch"
rm -rf "$root/root/wpe-bin"
mkdir -p "$root/root/wpe-bin"
# from the top: in a folder, archive takes only that folder
git -C "$here/../.." archive FETCH_HEAD | tar -x -C "$root/root/wpe-bin"
"$here/env.sh" run "$root" /bin/bash -c '
	set -e
	cd /root/wpe-bin
	sha256sum -c --quiet SHA256SUMS
	read -r version suite arch <VERSION
	. /etc/os-release
	[ "$suite" = "$VERSION_CODENAME" ] || { echo "built for $suite, this is $VERSION_CODENAME: build it again (tools/test/wpe.sh)"; exit 1; }
	env -u https_proxy -u HTTPS_PROXY DEBIAN_FRONTEND=noninteractive apt-get install -y -qq $(cat packages.txt) >/tmp/wpe-deps.log 2>&1 || { tail -20 /tmp/wpe-deps.log; exit 1; }
	cat wpe.tar.xz.* | tar -xJ -C /
	ldconfig
	echo "WPE WebKit $version restored"'
