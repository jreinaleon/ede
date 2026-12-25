#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# An Ubuntu 26.10 chroot that can build and test the whole desktop, the compositor included
# (it has wlroots 0.20), for machines that are not Debian sid: the cloud sessions. Needs root
# and debootstrap. The tree is seen inside at /src.
#
#   tools/test/env.sh setup [ROOT]              create it (or mount it again after a restart)
#   tools/test/env.sh run ROOT COMMAND...       run a command inside, with the proxy settings
#   tools/test/env.sh umount ROOT
#
# ROOT is /opt/stonking if not given to setup. A clean one without the tree, to try the
# package on: tools/test/env.sh clean ROOT.
set -eu
here=$(cd "$(dirname "$0")" && pwd)
tree=$(cd "$here/../.." && pwd)
mirror=${EDE_MIRROR:-http://archive.ubuntu.com/ubuntu}
suite=stonking

inside() { # ROOT [VAR=value...] command...
	local root=$1
	shift
	env -i HOME=/root PATH=/usr/sbin:/usr/bin:/sbin:/bin TERM=dumb LANG=C.UTF-8 "$@" </dev/null
}
chroot_env() { # ROOT command...: the proxy and its certificate, if there is one
	local root=$1
	shift
	local proxy=()
	if [ -n "${HTTPS_PROXY:-}" ]; then
		local ca=${SSL_CERT_FILE:-/etc/ssl/certs/ca-certificates.crt}
		cp "$ca" "$root/root/ca.crt"
		proxy=(https_proxy="$HTTPS_PROXY" HTTPS_PROXY="$HTTPS_PROXY" SSL_CERT_FILE=/root/ca.crt
			CURL_CA_BUNDLE=/root/ca.crt GIT_SSL_CAINFO=/root/ca.crt CARGO_HTTP_CAINFO=/root/ca.crt)
	fi
	inside "$root" "${proxy[@]}" /usr/sbin/chroot "$root" "$@"
}
bootstrap() { # ROOT
	[ -x "$1/usr/bin/apt-get" ] && return 0
	[ -e /usr/share/debootstrap/scripts/$suite ] || ln -s gutsy /usr/share/debootstrap/scripts/$suite
	debootstrap --variant=minbase $suite "$1" "$mirror"
}
mounts() { # ROOT
	local d
	for d in proc dev dev/pts sys; do
		mountpoint -q "$1/$d" || mount --bind "/$d" "$1/$d"
	done
}
apt_in() { # ROOT packages... (apt does not go through the proxy)
	local root=$1
	shift
	inside "$root" DEBIAN_FRONTEND=noninteractive /usr/sbin/chroot "$root" apt-get install -y -qq "$@" >"$root/tmp/apt.log" 2>&1 ||
		{ tail -20 "$root/tmp/apt.log"; exit 1; }
}

case ${1:-} in
setup)
	root=${2:-/opt/stonking}
	bootstrap "$root"
	mounts "$root"
	mkdir -p "$root/src"
	mountpoint -q "$root/src" || mount --bind "$tree" "$root/src"
	echo "deb $mirror $suite main universe" >"$root/etc/apt/sources.list"
	inside "$root" /usr/sbin/chroot "$root" apt-get update -qq
	# WPE WebKit is not packaged here: tools/test/wpe.sh builds it
	# shellcheck disable=SC2046
	apt_in "$root" $(grep -hvE '^\s*(#|$)' "$tree/tools/deps-build.txt" | grep -v libwpewebkit) \
		ca-certificates curl xz-utils grim python3 python3-dbus python3-gi fonts-dejavu-core \
		papirus-icon-theme adwaita-icon-theme shared-mime-info locales gstreamer1.0-tools
	grep -qx 'es_ES.UTF-8 UTF-8' "$root/etc/locale.gen" 2>/dev/null || echo 'es_ES.UTF-8 UTF-8' >>"$root/etc/locale.gen"
	inside "$root" /usr/sbin/chroot "$root" locale-gen >/dev/null
	;;
clean)
	root=$2
	bootstrap "$root"
	mounts "$root"
	echo "deb $mirror $suite main universe" >"$root/etc/apt/sources.list"
	inside "$root" /usr/sbin/chroot "$root" apt-get update -qq
	;;
run)
	root=$2
	shift 2
	chroot_env "$root" "$@"
	;;
umount)
	for d in src sys dev/pts dev proc; do
		! mountpoint -q "$2/$d" || umount "$2/$d"
	done
	;;
*)
	sed -n '4,15p' "$0"
	exit 1
	;;
esac
