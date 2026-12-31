#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Windows, headless (8.1.4): server-side frames drawn by the compositor, placement, focus
# colours, close / maximize / minimize buttons, double click on the title bar, moving by
# the title bar, resizing by a border, fixed-size and dialog windows, full screen, and the
# keyboard actions. Needs foot-free tools only: grim, python3 and `vinput` (a virtual pointer
# and keyboard; EDE_VINPUT or ~/ede-work/test/vinput). Exit 77 if one is missing.
# usage: windows.sh PATH-TO-ede-compositor PATH-TO-window-client PATH-TO-ipc_client.py
set -eu
bin=$1
client=$2
ipc=$3
vinput=${EDE_VINPUT:-$HOME/ede-work/test/vinput}
for tool in grim python3; do
	command -v "$tool" >/dev/null 2>&1 || { echo "skipped: $tool not found"; exit 77; }
done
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
	for f in "$dir"/w*.log; do [ -f "$f" ] && { echo "--- $f"; cat "$f"; }; done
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
send() { # vinput commands separated by \n
	printf "%b\n" "$1" > "$dir/vinput.fifo"
	sleep 0.4
}
ipc() { python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$1" >/dev/null || fail "ipc: $1"; }
# pixel X Y: the colour at that point of the screen, as "r g b"
pixel() {
	grim -t ppm "$dir/shot.ppm" || fail "grim"
	python3 -I - "$dir/shot.ppm" "$1" "$2" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
width = int(parts[1].split()[0])
x, y = int(sys.argv[2]), int(sys.argv[3])
i = (y * width + x) * 3
print(*parts[3][i:i + 3])
PY
}
expect_pixel() { # X Y "r g b" what
	got=$(pixel "$1" "$2")
	[ "$got" = "$3" ] || fail "$4: pixel $1,$2 is ($got), wanted ($3)"
}
start_window() { # name, args...
	name=$1; shift
	"$client" "$@" >"$dir/$name.log" 2>&1 &
	pids="$pids $!"
	last=$!
	wait_for "$dir/$name.log" "activated" 50 || fail "window $name did not come up"
}

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY

"$bin" --debug --test-protocols --timeout 150 >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/log" "IPC on" 100 || fail "no IPC"
export WAYLAND_DISPLAY=wayland-0
mkfifo "$dir/vinput.fifo"
"$vinput" "$dir/vinput.fifo" 1280 720 >"$dir/vinput.log" 2>&1 &
pids="$pids $!"
sleep 0.5

# Configuration through the IPC: frame look, and the keys that need no modifier.
ipc "set decoration.title_height 24"
ipc "set decoration.border_width 4"
ipc "set decoration.active_bg #204080"
ipc "set decoration.inactive_bg #404040"
ipc "bind F8 minimize-window"
ipc "bind F9 restore-window"
ipc "bind F10 maximize-window"
ipc "bind F11 close-window"
python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "set decoration.border_width 99" >/dev/null 2>&1 && fail "a border of 99 should be refused"
python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "set decoration.active_bg red" >/dev/null 2>&1 && fail "a colour that is not #rrggbb should be refused"
python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "set decoration.rounded yes" >/dev/null 2>&1 && fail "rounded takes only 0 or 1"
python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "set window.placement nowhere" >/dev/null 2>&1 && fail "a bad placement should be refused"
ipc "set window.double_click_ms 500"

# ---- first window: frame, placement, colours ----
start_window w1 --title "Hello" --size 400x300 --color 00aa00
grep -q "^mode server" "$dir/w1.log" || fail "the compositor did not choose server-side decoration"
grep -q "toplevel placed at 4,24 " "$dir/log" || fail "the first window is not at the corner of the free area"
sleep 0.3
expect_pixel 200 3 "32 64 128" "title bar, active"
expect_pixel 2 100 "32 64 128" "left border"
expect_pixel 100 100 "0 170 0" "client area"
expect_pixel 100 326 "32 64 128" "bottom border"
expect_pixel 406 100 "32 64 128" "right border"

# ---- rounded corners: only the outer corners of the frame are cut ----
corners="0,0 407,0 0,327 407,327" # the frame is 408x328 at 0,0
ipc "set decoration.rounded 1"
sleep 0.3
for at in $corners; do
	[ "$(pixel "${at%,*}" "${at#*,}")" != "32 64 128" ] || fail "rounded: the corner $at is still square"
done
expect_pixel 200 0 "32 64 128" "rounded: top edge"
expect_pixel 2 100 "32 64 128" "rounded: left border"
expect_pixel 200 327 "32 64 128" "rounded: bottom border"
expect_pixel 2 321 "32 64 128" "rounded: left border above the corner"
expect_pixel 4 323 "0 170 0" "rounded: the client keeps its corner"
expect_pixel 403 323 "0 170 0" "rounded: the client keeps its other corner"
ipc "set decoration.rounded 0"
sleep 0.3
for at in $corners; do
	expect_pixel "${at%,*}" "${at#*,}" "32 64 128" "square again"
done

# ---- second window: cascade, the first becomes inactive ----
start_window w2 --title "Second" --size 300x200 --color cc0000
grep -q "toplevel placed at 28,48 " "$dir/log" || fail "the second window does not cascade"
expect_pixel 200 3 "64 64 64" "title bar, inactive"
expect_pixel 380 300 "0 170 0" "first window is still there under the second"
expect_pixel 100 60 "204 0 0" "second window client area"

# ---- close button of the second window: frame 308 wide, buttons from the right ----
# title bar 24 high: pad 4, button 16 wide; close at 308-4-16 = 288..304 (+ frame x 24)
send "move 320 36\nclick"
wait_for "$dir/w2.log" "^closed" 30 || fail "the close button did not close the window"
sleep 0.4
expect_pixel 200 3 "32 64 128" "the first window is active again"

# ---- maximize button, and back ----
# frame 408 wide: maximize at 408-4-16-20 = 368..384 (centre 376)
send "move 376 12\nclick"
wait_for "$dir/w1.log" "configure 1280x696 maximized" 30 || fail "the maximize button did not maximize (1280x696 under the title bar)"
sleep 0.3
expect_pixel 640 360 "0 170 0" "maximized client area"
expect_pixel 640 10 "32 64 128" "title bar of the maximized window"
send "move 1254 12\nclick" # maximize button of the maximized window: frame is 1280 wide, 1280-4-16-20 = 1240..1256
wait_for "$dir/w1.log" "configure 400x300 activated" 30 || fail "the second click did not bring the size back"
expect_pixel 100 100 "0 170 0" "restored client area"

# ---- double click on the title bar ----
n=$(grep -c "maximized" "$dir/w1.log")
send "move 150 12\ndclick"
sleep 0.3
[ "$(grep -c "maximized" "$dir/w1.log")" -gt "$n" ] || fail "a double click on the title bar did not maximize"
send "move 150 12\ndclick"
sleep 0.3
tail -1 "$dir/w1.log" | grep -q "configure 400x300" || fail "a second double click did not restore"

# ---- move by the title bar ----
send "move 150 12\npress\nmove 250 112\nrelease"
sleep 0.3
expect_pixel 250 300 "0 170 0" "the window moved by 100,100 (client now at 104,124)"
expect_pixel 50 50 "0 0 0" "nothing is left where the window was"

# ---- resize by the right border ----
# frame of the window: x 100..508; right border 504..508
send "move 506 250\npress\nmove 606 250\nrelease"
wait_for "$dir/w1.log" "configure 500x300" 30 || fail "dragging the right border did not resize"
# the frame is grabbed up to 8 px outside it: its right side, then the bottom right corner
# (the client is now at 104,124, 500x300: the frame ends at x 608 and y 428)
send "move 613 250\npress\nmove 713 250\nrelease"
wait_for "$dir/w1.log" "configure 600x300" 30 || fail "dragging just outside the right border did not resize"
sleep 0.3
send "move 712 432\npress\nmove 762 482\nrelease"
wait_for "$dir/w1.log" "configure 6[45][0-9]x3[45][0-9]" 30 || fail "dragging just outside the corner did not resize"
send "move 300 60\nmove 306 60" >/dev/null
# the cursor image over a border
send "move 506 250"

# ---- keyboard actions on the window with the keyboard ----
send "key F8"
sleep 0.3
expect_pixel 300 250 "0 0 0" "minimized window is gone"
send "key F9"
sleep 0.3
expect_pixel 300 250 "0 170 0" "restored window is back"
send "key F10"
wait_for "$dir/w1.log" "configure 1280x696 maximized" 30 || fail "the maximize key did nothing"
send "key F10"
send "key F11"
wait_for "$dir/w1.log" "^closed" 30 || fail "the close key did nothing"

# ---- fixed size: in the middle, no maximize button, no resize ----
start_window w3 --title "Fixed" --size 300x200 --fixed
# With no parent and a fixed size it is a message box: centred, (1280-300)/2, (720-200)/2.
grep -q "toplevel placed at 490,260 " "$dir/log" || fail "a fixed-size window is not in the middle of the free area"
sleep 0.3
n=$(wc -l < "$dir/w3.log")
# frame 486..794 x 236..464: a double click on the title bar does not maximize it, and
# dragging the right border (790..794) does not resize it
send "move 600 248\ndclick"
send "move 792 350\npress\nmove 900 350\nrelease"
sleep 0.3
[ "$(wc -l < "$dir/w3.log")" -eq "$n" ] || fail "a fixed-size window was configured by the mouse"
kill "$last" 2>/dev/null || true

# ---- a dialog opens in the middle of its parent ----
start_window w4 --title "Dialog" --size 200x100 --parent
grep -q "mode server" "$dir/w4.log" || fail "dialog: no server-side decoration"
# The parent is the 500x400 one, placed first; the dialog (200x100) is centred on it.
set -- $(grep -o "toplevel placed at [0-9-]*,[0-9-]*" "$dir/log" | tail -2 | sed 's/.* at //; s/,/ /')
want_x=$(($1 + 150)); want_y=$(($2 + 150))
[ "$3 $4" = "$want_x $want_y" ] || fail "the dialog is at $3,$4, not in the middle of its parent ($want_x,$want_y)"
kill "$last" 2>/dev/null || true

# ---- clicking the parent gives it the focus, unless the dialog is modal (xdg-dialog) ----
for kind in plain modal; do
	flag=""
	[ "$kind" = modal ] && flag=--modal
	start_window "d-$kind" --title "Dialog" --size 200x100 --parent $flag
	sleep 0.5
	set -- $(grep -o "toplevel placed at [0-9-]*,[0-9-]*" "$dir/log" | tail -2 | sed 's/.* at //; s/,/ /')
	send "move $(($1 + 20)) $(($2 + 20))\nclick"
	sleep 0.3
	# only the dialog has a frame (the parent does not ask for one), so look at its title bar
	if [ "$kind" = modal ]; then
		expect_pixel $(($3 + 10)) $(($4 - 12)) "32 64 128" "the modal dialog keeps the focus"
	else
		expect_pixel $(($3 + 10)) $(($4 - 12)) "64 64 64" "the parent of a plain dialog takes the focus"
	fi
	kill "$last" 2>/dev/null || true
	sleep 0.5
done

# ---- the client asks for full screen and for maximized later (SIGUSR1 / SIGUSR2) ----
start_window w8 --title "Asks" --size 400x300 --color 00aa00
n8=$(wc -l < "$dir/w8.log")
kill -USR1 "$last"
wait_for "$dir/w8.log" "configure 1280x720 fullscreen" 30 || fail "a later full screen request was not granted"
sleep 0.3
expect_pixel 5 5 "0 170 0" "full screen has no frame"
kill -USR1 "$last"
wait_for "$dir/w8.log" "configure 400x300 activated" 30 || fail "leaving full screen did not bring the size back"
sleep 0.3
kill -USR2 "$last"
wait_for "$dir/w8.log" "configure 1280x696 maximized" 30 || fail "a later maximize request was not granted"
kill -USR1 "$last" # full screen from maximized, and back to maximized
wait_for "$dir/w8.log" "configure 1280x720 maximized fullscreen" 30 || fail "full screen from maximized"
kill -USR1 "$last"
sleep 0.5
tail -1 "$dir/w8.log" | grep -q "configure 1280x696 maximized" || fail "leaving full screen did not go back to maximized"
kill -USR2 "$last"
sleep 0.5
tail -1 "$dir/w8.log" | grep -q "configure 400x300" || fail "unmaximize after all of it did not restore the size"
kill "$last" 2>/dev/null || true

# ---- full screen and maximized from the start ----
start_window w5 --title "Full" --full
grep -q "configure 1280x720 fullscreen" "$dir/w5.log" || fail "full screen is not the whole output"
sleep 0.3
expect_pixel 5 5 "0 170 0" "no frame in full screen"
kill "$last" 2>/dev/null || true
start_window w6 --title "Max" --max
grep -q "configure 1280x696 maximized" "$dir/w6.log" || fail "a window that asks to start maximized is not"
kill "$last" 2>/dev/null || true

# ---- the placement can be changed ----
ipc "set window.placement center"
start_window w7 --title "Centre" --size 400x300
grep -q "toplevel placed at 440,210 " "$dir/log" || fail "centred placement"
kill "$last" 2>/dev/null || true

kill -0 "$pid" 2>/dev/null || fail "the compositor died"
kill -TERM "$pid"
status=0
wait "$pid" || status=$?
pid=
[ "$status" -eq 0 ] || fail "dirty exit ($status)"
echo "ok"
