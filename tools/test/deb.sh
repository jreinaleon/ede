#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Builds the .deb in the chroot of env.sh, installs it in a clean one and starts the session on
# a headless screen (pending-tests 2.9, without a display manager). Run outside, as root.
#   tools/test/deb.sh [ROOT] [CLEAN_ROOT]    the screenshot is left in CLEAN_ROOT/tmp/session.png
set -euo pipefail
here=$(cd "$(dirname "$0")" && pwd)
root=${1:-/opt/stonking}
clean=${2:-/opt/clean}
"$here/env.sh" run "$root" /bin/bash -c '
	set -e
	cd /src
	# without the browser: the clean system would not have the WPE built by hand
	grep -vx ede-web tools/repos.txt >/tmp/repos.deb
	rm -rf /root/deb
	EDE_REPOS_FILE=/tmp/repos.deb BUILD_DIR=/root/build-deb tools/make-deb.sh --no-namespace --src /root --out /root/deb'
"$here/env.sh" clean "$clean"
cp "$root"/root/deb/*.deb "$clean/tmp/ede.deb"
"$here/env.sh" run "$clean" /bin/bash -c '
	set -e
	export DEBIAN_FRONTEND=noninteractive
	unset https_proxy HTTPS_PROXY
	apt-get install -y -qq --no-install-recommends /tmp/ede.deb grim dbus-daemon dbus-session-bus-common papirus-icon-theme fonts-dejavu-core >/tmp/install.log 2>&1 || { tail -20 /tmp/install.log; exit 1; }
	rm -rf /tmp/s && mkdir -p -m 700 /tmp/s/home
	export HOME=/tmp/s/home XDG_RUNTIME_DIR=/tmp/s WLR_BACKENDS=headless WLR_RENDERER=pixman
	timeout 20 dbus-run-session startede-compositor >/dev/null 2>&1 &
	sleep 8
	WAYLAND_DISPLAY=wayland-0 grim /tmp/session.png
	for p in ede-compositor ede-panel ede-desktop; do
		pgrep -x "$p" >/dev/null 2>&1 || grep -qx "$p" /proc/[0-9]*/comm || { echo "FAIL: $p is not running"; exit 1; }
	done
	wait || true
	echo "ok    the package installs and the session starts"'
