#!/bin/sh
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Starts every EDE program on a headless ede-compositor and reports those that die on their
# own or print a crash. No screen or input device is touched. A screenshot of each one is left
# in OUTDIR, to be looked at. It does not check what the programs do.
#
# usage: tools/smoke-test.sh PREFIX OUTDIR [PROGRAM...]     (LC_ALL picks the language)
set -u
prefix=$(cd "$1" && pwd)
mkdir -p "$2"
out=$(cd "$2" && pwd)
shift 2

# not programs with a window of their own (command line tools, helpers, the session itself)
skip=" ede-compositor ede-compositor-apply ede-db ede-db-build ede-greeter-session ede-login-admin
ede-output-power ede-screen-lock ede-swaylock ede-session-autostart ede-tip-compiler edelib-catchsegv
edelib-convert-icontheme edelib-mk-indextheme edesheet-eval fltk-config startede-compositor
startede-labwc "
# these may end by themselves: no service to talk to, nothing to show, or they only start another
may_end=" ede-bug-report ede-crasher ede-launch ede-dialog ede-autostart ede-help ede-idle
ede-polkit-agent ede-notify-daemon
ede-removable-media ede-keyring-prompt "

if [ $# -eq 0 ]; then
	for p in "$prefix"/bin/*; do
		n=$(basename "$p")
		case " $(echo $skip) " in *" $n "*) ;; *) set -- "$@" "$n" ;; esac
	done
fi

dir=$(mktemp -d)
chmod 700 "$dir"
mkdir -p "$dir/home/Desktop" "$dir/config"
export HOME="$dir/home" XDG_CONFIG_HOME="$dir/config" XDG_RUNTIME_DIR="$dir" XDG_DATA_HOME="$dir/home/.local/share"
export PATH="$prefix/bin:$PATH" LD_LIBRARY_PATH="$prefix/lib" XDG_DATA_DIRS="$prefix/share:/usr/share"
export XDG_CONFIG_DIRS="$prefix/etc/xdg:/etc/xdg" XDG_MENU_PREFIX=ede-
unset WAYLAND_DISPLAY DISPLAY

WLR_BACKENDS=headless WLR_RENDERER=pixman "$prefix/bin/ede-compositor" >"$out/compositor.log" 2>&1 &
comp=$!
trap 'kill $comp 2>/dev/null; rm -rf "$dir"' EXIT
i=0
until [ -S "$dir/wayland-0" ]; do
	i=$((i + 1))
	[ $i -le 50 ] || { echo "FAIL: the compositor did not start"; exit 1; }
	sleep 0.1
done
export WAYLAND_DISPLAY=wayland-0
sleep 0.5
grim "$dir/empty.png"

failed=0
for n in "$@"; do
	# its own process group, so that the windows its children open go with it
	setsid "$prefix/bin/$n" >"$out/$n.log" 2>&1 </dev/null &
	p=$!
	sleep 2.5
	grim "$out/$n.png"
	window=window
	cmp -s "$out/$n.png" "$dir/empty.png" && window="no window"
	if kill -0 $p 2>/dev/null; then
		state=running
	else
		wait $p
		rc=$?
		state="ended with $rc"
		case " $(echo $may_end) " in *" $n "*) if [ $rc -gt 128 ] && [ $rc -le 192 ]; then state="CRASH ($rc)"; fi ;;
		*) state="FAIL ($state)" ;; esac
	fi
	kill -- -$p 2>/dev/null
	sleep 0.3
	kill -9 -- -$p 2>/dev/null
	wait $p 2>/dev/null
	grep -qE 'Segmentation|core dumped|Assertion|terminate called|AddressSanitizer' "$out/$n.log" && state="CRASH (see log)"
	case $state in *CRASH* | *FAIL*) failed=$((failed + 1)) ;; esac
	printf '%-28s %-10s %s\n' "$n" "$window" "$state"
	kill -0 $comp 2>/dev/null || { echo "FAIL: the compositor died with $n"; exit 1; }
done
echo "$# programs, $failed failed"
[ $failed -eq 0 ]
