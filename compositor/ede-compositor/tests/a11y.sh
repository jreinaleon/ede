#!/bin/sh
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Accessibility, headless: sticky, slow, bounce and mouse keys, the screen magnifier and the
# keyboard monitor a screen reader uses (org.freedesktop.a11y.Manager). Needs grim, python3 with
# gi, dbus-run-session and `vinput` (EDE_VINPUT or ~/ede-work/test/vinput). Exit 77 if one is
# missing.
# usage: a11y.sh PATH-TO-ede-compositor PATH-TO-window-client PATH-TO-ipc_client.py PATH-TO-a11y_client.py
set -eu
bin=$1
client=$2
ipc=$3
reader=$4
vinput=${EDE_VINPUT:-$HOME/ede-work/test/vinput}
for tool in grim python3 dbus-run-session; do
	command -v "$tool" >/dev/null 2>&1 || { echo "skipped: $tool not found"; exit 77; }
done
python3 -I -c 'import gi.repository.Gio' 2>/dev/null || { echo "skipped: python3 gi not found"; exit 77; }
[ -x "$vinput" ] || { echo "skipped: vinput not found (EDE_VINPUT)"; exit 77; }
# A session bus of its own: the test must not touch the one of the person.
[ "${EDE_A11Y_BUS:-}" ] || exec env EDE_A11Y_BUS=1 dbus-run-session -- "$0" "$@"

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
	echo "--- compositor"; tail -n 60 "$dir/log"
	echo "--- reader"; cat "$dir/reader.log" 2>/dev/null || true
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
send() { printf "%s\n" "$1" > "$dir/vinput.fifo"; sleep "${2:-0.3}"; }
ipc() { python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$1" >/dev/null || fail "ipc: $1"; }
refused() { python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$1" >/dev/null 2>&1 && fail "'$1' should be refused"; true; }
ran() { [ -e "$dir/mark" ] || fail "$1"; rm -f "$dir/mark"; }
not_ran() { [ ! -e "$dir/mark" ] || fail "$1"; }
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

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY

"$bin" --debug --test-protocols --timeout 150 >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/log" "IPC on" 100 || fail "no IPC"
export WAYLAND_DISPLAY=wayland-0
mkfifo "$dir/vinput.fifo" "$dir/reader.fifo"
"$vinput" "$dir/vinput.fifo" 1280 720 >"$dir/vinput.log" 2>&1 &
pids="$pids $!"
sleep 0.5

for bad in "set keyboard.sticky_keys 2" "set keyboard.sticky_keys" "set keyboard.slow_keys_ms 5001" \
	"set keyboard.slow_keys_ms -1" "set keyboard.bounce_keys_ms x" "set keyboard.mouse_keys on" \
	"set keyboard.mouse_keys_speed 50" "set keyboard.toggle_notice 2" "set magnifier.factor 0.5" \
	"set magnifier.factor 17" "set magnifier.factor 1.2.3" "set magnifier.step 1" \
	"bind F9 zoom-in 2" "bind F9 toggle-sticky-keys now" "bind Button1 zoom-in"; do
	refused "$bad"
done

ipc "bind Shift+F2 exec touch $dir/mark"
ipc "bind F1 exec touch $dir/mark"
ipc "bind Super_L exec touch $dir/mark"

# ---- sticky keys ----
send "key Shift_L"; send "key F2"
not_ran "without sticky keys Shift must not stick"
ipc "set keyboard.sticky_keys 1"
send "key Shift_L"; send "key F2" 0.5
ran "sticky Shift did not apply to the next key"
send "key F2"
not_ran "a latched Shift must last one key"
send "key Shift_L"; send "key Shift_L"
send "key F2" 0.5; ran "locked Shift: first key"
send "key F2" 0.5; ran "locked Shift: second key"
send "key Shift_L"; send "key F2"
not_ran "the third tap must unlock Shift"
send "keydown Shift_L"; send "key a"; send "keyup Shift_L"; send "key F2"
not_ran "Shift used with another key must not latch"
send "key Super_L" 0.5
not_ran "with sticky keys the first tap of Super only latches"
send "key Super_L" 0.5
ran "the second tap of Super runs its binding"
send "key Shift_L"
ipc "set keyboard.sticky_keys 0"
send "key F2"
not_ran "turning sticky keys off must release the latch"

# ---- slow keys ----
ipc "set keyboard.slow_keys_ms 600"
send "key F1" 1
not_ran "slow keys: a short press must not count"
send "keydown F1" 0.2
not_ran "slow keys: not before the time"
sleep 0.8
ran "slow keys: a held key must count"
send "keyup F1"
ipc "set keyboard.slow_keys_ms 0"

# ---- bounce keys ----
ipc "bind F3 exec sh -c 'echo x >> $dir/count'"
ipc "set keyboard.bounce_keys_ms 1000"
printf "key F3\nkey F3\n" > "$dir/vinput.fifo"
sleep 1.3
[ "$(wc -l < "$dir/count")" = 1 ] || fail "bounce keys: the second press must be ignored"
send "key F3" 0.5
[ "$(wc -l < "$dir/count")" = 2 ] || fail "bounce keys: a later press must count"
ipc "set keyboard.bounce_keys_ms 0"

# ---- toggles from keys ----
ipc "bind F4 toggle-slow-keys"
ipc "bind F5 toggle-sticky-keys"
send "key F5"; send "key Shift_L"; send "key F2" 0.5
ran "toggle-sticky-keys did not turn them on"
send "key F5"; send "key Shift_L"; send "key F2"
not_ran "toggle-sticky-keys did not turn them off"

# ---- magnifier ----
"$client" --title A --size 300x200 --color cc0000 >"$dir/A.log" 2>&1 &
pids="$pids $!"
wait_for "$dir/A.log" "activated" 50 || fail "the window did not come up"
sleep 0.3
expect_pixel 100 100 "204 0 0" "the window is where the test expects it"
expect_pixel 500 300 "0 0 0" "empty right of the window"
ipc "bind F6 zoom-in"
ipc "bind F7 zoom-out"
ipc "bind F8 zoom-reset"
send "move 0 0"
ipc "set magnifier.factor 4"
sleep 0.3
expect_pixel 500 300 "204 0 0" "zoomed 4 times at the top left corner"
send "move 1279 719" 0.5
expect_pixel 500 300 "0 0 0" "the zoomed view follows the pointer"
send "key F8" 0.5
expect_pixel 100 100 "204 0 0" "zoom-reset"
expect_pixel 500 300 "0 0 0" "zoom-reset shows the screen as it is"
send "move 0 0"
ipc "set magnifier.step 4"
send "key F6" 0.5
expect_pixel 500 300 "204 0 0" "zoom-in"
send "key F7" 0.5
expect_pixel 500 300 "0 0 0" "zoom-out"

# ---- the keyboard monitor ----
exec 3<>"$dir/reader.fifo"
python3 -I "$reader" <&3 >"$dir/reader.log" 2>&1 &
pids="$pids $!"
wait_for "$dir/reader.log" "^ready" 50 || fail "the reader did not start"
tell() { mark=$(wc -l < "$dir/reader.log"); printf "%s\n" "$1" >&3; sleep 0.5; }
since() { tail -n +$((mark + 1)) "$dir/reader.log"; }
heard() { since | grep -q -- "$1" || fail "$2: the reader did not get '$1'"; }
deaf() { ! since | grep -q -- "$1" || fail "$2: the reader got '$1'"; }
type_() { mark=$(wc -l < "$dir/reader.log"); send "$1" 0.5; }

tell "grab"; heard "AccessDenied" "only a screen reader may grab"
tell "pointer"; heard "AccessDenied" "only a screen reader may ask for the pointer"
tell "own"; heard "ok own" "own"
type_ "key F1"; ran "a key with no grab"; deaf "^key " "nothing asked for, nothing sent"
tell "watch"; heard "ok WatchKeyboard" "watch"
type_ "key F1"; ran "a watched key still works"
heard "^key 0 0 ffbe 0 " "press of F1"; heard "^key 1 0 ffbe 0 " "release of F1"
tell "unwatch"
tell "grab"; heard "ok GrabKeyboard" "grab"
type_ "key F1"; not_ran "a grabbed key must not run its binding"
heard "^key 0 0 ffbe " "a grabbed key is sent"
tell "ungrab"
# F1 alone, and Insert (ff63) as the screen reader key.
tell "grabs ff63 ffbe:0"; heard "ok SetKeyGrabs" "set grabs"
type_ "key F1"; not_ran "F1 is grabbed"; heard "^key 0 0 ffbe " "F1 reaches the reader"
type_ "key F2"; deaf "^key " "F2 is not grabbed"
send "keydown Insert"
type_ "key F3"; heard "^key 0 0 ffc0 " "a key with the screen reader key held is the reader's"
send "keyup Insert" 1
type_ "key F3"; deaf "^key " "after the release F3 is free again"
tell "disown"
type_ "key F1"; ran "the grabs do not outlive the reader"
tell "own"
tell "grabs - -"
tell "watch"
send "move 100 100"
tell "pointer"; heard "ok QueryPointer {'pid': <\?[0-9]" "the pointer is over a window"
type_ "move 110 110"; heard "^moved" "one signal after the pointer moved"
type_ "move 120 120"; deaf "^moved" "only one signal per question"

# ---- mouse keys ----
ipc "set magnifier.factor 1"
ipc "set keyboard.mouse_keys 1"
ipc "set keyboard.mouse_keys_speed 3000"
send "move 1000 100"
tell "pointer"; heard "UnknownToplevel" "no window under the pointer"
send "keydown KP_Left" 2
send "keyup KP_Left" 0.3
tell "pointer"; heard "UnknownToplevel" "moved past the window to the left edge"
send "keydown KP_Right" 0.3
send "keyup KP_Right" 0.3
tell "pointer"; heard "ok QueryPointer" "mouse keys move the pointer"
since | grep "ok QueryPointer" >"$dir/before"
for _ in 1 2 3 4 5; do send "key KP_Right" 0.05; done
tell "pointer"
since | grep "ok QueryPointer" >"$dir/after"
cmp -s "$dir/before" "$dir/after" && fail "a tap of a mouse key moves the pointer"

tell "quit"
kill -0 "$pid" 2>/dev/null || fail "the compositor died"
echo "a11y: ok"
