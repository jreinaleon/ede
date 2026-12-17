#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Protocols of the daily session (8.1.6), headless: the globals are offered, the clipboard and
# the primary selection pass text from one client to another. Needs `vinput` (EDE_VINPUT or
# ~/ede-work/test/vinput): a window only gets the keyboard if the seat has one. Exit 77 if missing.
# usage: session.sh PATH-TO-ede-compositor PATH-TO-session-client PATH-TO-ipc_client.py
set -eu
bin=$1
client=$2
vinput=${EDE_VINPUT:-$HOME/ede-work/test/vinput}
[ -x "$vinput" ] || { echo "skipped: vinput not found (EDE_VINPUT)"; exit 77; }

dir=$(mktemp -d)
chmod 700 "$dir"
pid=
pids=
cleanup() {
	for p in $pids; do kill "$p" 2>/dev/null || true; done
	[ -n "$pid" ] && kill "$pid" 2>/dev/null || true
	rm -rf "$dir"
}
trap cleanup EXIT
fail() {
	echo "FAIL: $1"
	echo "--- compositor"; cat "$dir/log"
	for f in "$dir"/*.out; do [ -e "$f" ] && { echo "--- $f"; cat "$f"; }; done
	exit 1
}
wait_for() { # file, pattern, tenths of a second
	i=0
	until grep -q -- "$2" "$1" 2>/dev/null; do
		i=$((i + 1))
		[ "$i" -le "$3" ] || return 1
		kill -0 "$pid" 2>/dev/null || return 1
		sleep 0.1
	done
}
run() { # name, args...: a client in the background
	name=$1; shift
	"$client" "$@" >"$dir/$name.out" 2>&1 &
	pids="$pids $!"
}

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY
"$bin" --debug --test-protocols --timeout 100 >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/log" "IPC on" 100 || fail "no IPC"
export WAYLAND_DISPLAY=wayland-0
mkfifo "$dir/vinput.fifo"
"$vinput" "$dir/vinput.fifo" 1280 720 >"$dir/vinput.log" 2>&1 &
pids="$pids $!"
sleep 0.5

# 1. the globals this phase adds
"$client" globals >"$dir/globals.out" 2>&1 || fail "cannot list the globals"
for g in wl_data_device_manager zwp_primary_selection_device_manager_v1 wp_viewporter \
	wp_cursor_shape_manager_v1 xdg_activation_v1; do
	grep -qx "global $g" "$dir/globals.out" || fail "the compositor does not offer $g"
done

# 2. clipboard: A copies, B (opened later, so it gets the keyboard) pastes
run a --copy "hello clipboard"
wait_for "$dir/a.out" "^copied" 50 || fail "A did not copy"
run b --paste
wait_for "$dir/b.out" "^pasted hello clipboard$" 50 || fail "B did not paste the clipboard"
wait_for "$dir/a.out" "^sent" 20 || fail "A was not asked for its data"

# 3. primary selection, the same way (windows C and D)
run c --primary-copy "hello primary"
wait_for "$dir/c.out" "^copied" 50 || fail "C did not set the primary selection"
run d --primary-paste
wait_for "$dir/d.out" "^pasted hello primary$" 50 || fail "D did not paste the primary selection"

echo "session: ok"
