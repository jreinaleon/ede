#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Protocols of the daily session (8.1.6), headless: the globals are offered, the clipboard and
# the primary selection pass text from one client to another. Needs `vinput` (EDE_VINPUT or
# ~/ede-work/test/vinput): a window only gets the keyboard if the seat has one. Exit 77 if missing.
# usage: session.sh PATH-TO-ede-compositor PATH-TO-session-client PATH-TO-ipc_client.py PATH-TO-layer-client
set -eu
bin=$1
client=$2
ipc_client=$3
layer_client=$4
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

ipc() { python3 -I "$ipc_client" "$dir/ede-compositor-wayland-0.sock" send "$1" >/dev/null || fail "ipc: $1"; }
key() { printf "key %s\n" "$1" > "$dir/vinput.fifo"; sleep 0.4; }
# Python helpers on a grim screenshot: the colour of a pixel, whether a colour is on screen, and
# how many rows of a colour run down from the top of its bounding box (the title bar).
shot() { grim -t ppm "$dir/shot.ppm" || fail "grim"; }
pixel() { shot; python3 -I - "$dir/shot.ppm" "$1" "$2" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
width = int(parts[1].split()[0])
x, y = int(sys.argv[2]), int(sys.argv[3])
i = (y * width + x) * 3
print(*parts[3][i:i + 3])
PY
}
has_color() { shot; python3 -I - "$dir/shot.ppm" "$1" "$2" "$3" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
want = bytes(int(v) for v in sys.argv[2:5])
sys.exit(0 if want in [parts[3][i:i + 3] for i in range(0, len(parts[3]) - 2, 3)] else 1)
PY
}
title_rows() { shot; python3 -I - "$dir/shot.ppm" "$1" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
width, height = (int(v) for v in parts[1].split())
px = parts[3]
bg = bytes((47, 93, 138))
def at(x, y):
    i = (y * width + x) * 3
    return px[i:i + 3]
left = top = None
for y in range(height):
    for x in range(width):
        if at(x, y) == bg:
            left, top = x, y
            break
    if left is not None:
        break
if left is None:
    print(0)
else:
    # just inside the border (4 logical px) and left of the title text
    x = left + int(4 * float(sys.argv[2]) + 0.5) + 1
    n = 0
    while top + n < height and at(x, top + n) == bg:
        n += 1
    print(n)
PY
}

# 1. the globals this phase adds
"$client" globals >"$dir/globals.out" 2>&1 || fail "cannot list the globals"
for g in wl_data_device_manager zwp_primary_selection_device_manager_v1 wp_viewporter \
	wp_cursor_shape_manager_v1 xdg_activation_v1 wp_fractional_scale_manager_v1 ext_idle_notifier_v1 \
	zwp_idle_inhibit_manager_v1 zwlr_output_power_manager_v1 ext_session_lock_manager_v1 \
	ext_data_control_manager_v1 zwlr_data_control_manager_v1; do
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

# 3b. data-control: a program with no window reads and sets the clipboard, and is told of
# changes (what the clipboard history does). Needs wl-clipboard; skipped without it.
if command -v wl-copy >/dev/null 2>&1 && command -v wl-paste >/dev/null 2>&1; then
	wl-paste --type text --watch sh -c 'cat; echo' >"$dir/watch.out" 2>&1 &
	pids="$pids $!"
	run e --copy "seen by the watcher"
	wait_for "$dir/watch.out" "^seen by the watcher$" 50 || fail "the watcher did not get the clipboard"
	wl-copy "set without a window" >"$dir/wlcopy.out" 2>&1 || fail "wl-copy failed"
	wait_for "$dir/watch.out" "^set without a window$" 50 || fail "the watcher did not see wl-copy"
	run f --paste
	wait_for "$dir/f.out" "^pasted set without a window$" 50 || fail "a window did not paste what wl-copy set"
	wl-copy --clear
else
	echo "data-control round trip skipped: wl-clipboard not found"
fi

# 4. idle: a notification after the time, activity ends it; a visible inhibitor holds it off
for tool in grim python3; do command -v "$tool" >/dev/null 2>&1 || { echo "skipped: $tool not found"; exit 77; }; done
run idle --idle 500
wait_for "$dir/idle.out" "^ready" 50 || fail "idle client did not start"
wait_for "$dir/idle.out" "^idled" 30 || fail "no idle notification after the timeout"
printf "move 300 300\n" > "$dir/vinput.fifo"
wait_for "$dir/idle.out" "^resumed" 20 || fail "activity did not end the idle state"
run inhibit --inhibit
wait_for "$dir/inhibit.out" "^inhibiting" 50 || fail "inhibitor did not start"
sleep 0.5
printf "move 310 310\n" > "$dir/vinput.fifo"; sleep 0.3
n=$(grep -c '^idled' "$dir/idle.out")
sleep 1.5
[ "$(grep -c '^idled' "$dir/idle.out")" = "$n" ] || fail "idle came while a window held it off"
inhibit_pid=${pids##* }
kill "$inhibit_pid"; wait "$inhibit_pid" 2>/dev/null || true
wait_for "$dir/idle.out" "^resumed" 5 || true
sleep 1.5
[ "$(grep -c '^idled' "$dir/idle.out")" -gt "$n" ] || fail "idle did not come back after the inhibitor went away"

# 5. output power
run power_off --power off
wait_for "$dir/power_off.out" "^mode off" 30 || fail "the output did not go off"
run power_on --power on
wait_for "$dir/power_on.out" "^mode on" 30 || fail "the output did not come back"

# 6. session lock: covers the screen, takes the input, a second lock is refused, a dead locker
# leaves the session locked, another one can take over and unlock.
ipc "bind F9 exec touch $dir/f9"
run shown --copy "x"
wait_for "$dir/shown.out" "^copied" 50 || fail "no window to hide"
sleep 0.5
has_color 32 96 192 || fail "the window is not on screen before the lock"
run lock1 --lock hold
wait_for "$dir/lock1.out" "^locked" 50 || fail "no locked event"
grep -q "^lock-surface 1280x720" "$dir/lock1.out" || fail "the lock surface got the wrong size"
[ "$(pixel 100 100)" = "204 0 0" ] || fail "the lock surface is not on screen"
! has_color 32 96 192 || fail "a window shows through the lock"
key F9
[ ! -e "$dir/f9" ] || fail "a binding ran while locked"
run lock2 --lock hold
wait_for "$dir/lock2.out" "^finished" 30 || fail "a second lock was not refused"
lock1_pid=$(pgrep -f "session-client --lock hold" | head -n 1)
kill "$lock1_pid"
sleep 0.5
[ "$(pixel 100 100)" = "0 0 0" ] || fail "the session did not stay locked (black) after the locker died"
run lock3 --lock unlock
wait_for "$dir/lock3.out" "^unlocked" 50 || fail "the second locker could not take over and unlock"
sleep 0.5
has_color 32 96 192 || fail "the window did not come back after the unlock"
key F9
[ -e "$dir/f9" ] || fail "bindings do not run after the unlock"

# 6b. locking while a menu is open (idle lock): the menu's grab must not keep the keyboard
run menu --menu
wait_for "$dir/menu.out" "^menu$" 50 || fail "the menu did not open"
run lock4 --lock type
wait_for "$dir/lock4.out" "^locked" 50 || fail "no locked event with a menu open"
key a
wait_for "$dir/lock4.out" "^unlocked" 30 || fail "the locker got no key with a menu open"
wait_for "$dir/menu.out" "^menu-done" 30 || fail "the menu was not closed by the lock"

# 6c. a launcher that asks for the keyboard while the session is locked does not get it
run lock5 --lock type
wait_for "$dir/lock5.out" "^locked" 50 || fail "no locked event"
"$layer_client" --layer overlay --keyboard >"$dir/launcher.out" 2>&1 &
launcher_pid=$!
pids="$pids $launcher_pid"
wait_for "$dir/launcher.out" "^configured" 50 || fail "the launcher did not start"
sleep 0.5
key a
wait_for "$dir/lock5.out" "^unlocked" 30 || fail "a layer surface took the keyboard from the locker"
kill "$launcher_pid"

# 7. fractional scale: clients are told, frames are drawn at the real pixel size
run scale1 --scale
wait_for "$dir/scale1.out" "^preferred_scale 120" 30 || fail "preferred scale at 1.0 is not 120"
ipc "set decoration.title_height 24"
[ "$(title_rows 1)" = 24 ] || fail "title bar at scale 1 is not 24 rows: $(title_rows 1)"
ipc "set output.HEADLESS-1.scale 1.5"
wait_for "$dir/scale1.out" "^preferred_scale 180" 30 || fail "preferred scale at 1.5 is not 180"
sleep 0.5
rows=$(title_rows 1.5)
[ "$rows" -ge 35 ] && [ "$rows" -le 37 ] || fail "title bar at scale 1.5 is $rows rows, wanted 36"
for bad in "set output.HEADLESS-1.scale 0.5" "set output.HEADLESS-1.scale 4.5" "set output.HEADLESS-1.scale 1..5" \
	"set output.HEADLESS-1.scale x" "set output.HEADLESS-1.scale -2"; do
	python3 -I "$ipc_client" "$dir/ede-compositor-wayland-0.sock" send "$bad" >/dev/null 2>&1 && fail "'$bad' should be refused"
done

echo "session: ok"
