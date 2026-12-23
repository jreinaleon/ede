#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Workspaces, the taskbar protocol and the pager protocol, headless (8.1.5): windows hide and
# show with their workspace, a new window opens on the shown workspace, moving a window to
# another workspace, Super+Tab-style cycling, and the requests a taskbar (wlr-foreign-toplevel)
# and a pager (ext-workspace) make. Needs grim, python3 and `vinput` (EDE_VINPUT or
# ~/ede-work/test/vinput). Exit 77 if one is missing.
# usage: workspaces.sh PATH-TO-ede-compositor PATH-TO-window-client PATH-TO-shell-client PATH-TO-ipc_client.py
set -eu
bin=$1
client=$2
shell_client=$3
ipc=$4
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
	echo "--- shell client"; cat "$dir/shell.log"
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
# What the shell client printed since the last mark.
mark() { mark_n=$(wc -l < "$dir/shell.log"); }
seen() { # pattern: seen after the mark, waiting up to 3 s
	i=0
	until tail -n +$((mark_n + 1)) "$dir/shell.log" | grep -q -- "$1"; do
		i=$((i + 1))
		[ "$i" -le 30 ] || return 1
		sleep 0.1
	done
}
expect() { seen "$1" || fail "$2: the shell client did not see '$1'"; }
refuse() { # pattern that must NOT have been seen after the mark
	sleep 0.5
	! tail -n +$((mark_n + 1)) "$dir/shell.log" | grep -q -- "$1" || fail "$2: the shell client saw '$1'"
}
key() { mark; printf "key %s\n" "$1" > "$dir/vinput.fifo"; sleep 0.4; }
say() { mark; printf "%s\n" "$1" >&3; sleep 0.4; } # a line to the shell client
ipc() { python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$1" >/dev/null || fail "ipc: $1"; }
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
	wait_for "$dir/$name.log" "activated" 50 || fail "window $name did not come up"
	sleep 0.3
}

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY

"$bin" --debug --test-protocols --timeout 150 >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/log" "IPC on" 100 || fail "no IPC"
export WAYLAND_DISPLAY=wayland-0
mkfifo "$dir/vinput.fifo" "$dir/shell.fifo"
"$vinput" "$dir/vinput.fifo" 1280 720 >"$dir/vinput.log" 2>&1 &
pids="$pids $!"
sleep 0.5

ipc "set workspace.notice_ms 0" # the notice is checked at the end, alone
ipc "set decoration.title_height 24"
ipc "set decoration.border_width 4"
ipc "bind F1 workspace 1"
ipc "bind F2 workspace 2"
ipc "bind F3 move-to-workspace 1"
ipc "bind F4 move-to-workspace 2"
ipc "bind F5 cycle-window"
ipc "bind F6 next-workspace"
ipc "bind F7 prev-workspace"
for bad in "bind F8 workspace 0" "bind F8 workspace 5" "bind F8 workspace x" "bind F8 workspace" \
	"bind F8 next-workspace 2" "bind F8 cycle-window now" "bind Button1 workspace 1"; do
	python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$bad" >/dev/null 2>&1 && fail "'$bad' should be refused"
done

# The taskbar and the pager.
exec 3<>"$dir/shell.fifo"
"$shell_client" <&3 >"$dir/shell.log" 2>&1 &
pids="$pids $!"
wait_for "$dir/shell.log" "^ready" 50 || fail "the shell client did not start (protocols missing?)"
mark_n=0
for n in 1 2 3 4; do
	expect "^workspace $n " "the pager lists workspace $n"
done
seen "^workspace 1 active" || fail "workspace 1 is not the active one at the start"
seen "^workspace 5 " && fail "there is a fifth workspace"
expect_pixel 100 100 "0 0 0" "empty screen"

# ---- two windows on workspace 1 ----
mark
start_window A --title A --size 400x300 --color 00aa00
start_window B --title B --size 300x200 --color cc0000
expect "^toplevel A" "the taskbar lists A"
expect "^toplevel B activated" "the taskbar sees B active"
expect_pixel 380 300 "0 170 0" "A is shown"
expect_pixel 100 100 "204 0 0" "B is shown"

# ---- workspace 2: the windows are hidden, a new one opens there ----
key F2
expect "^workspace 2 active" "the pager sees workspace 2"
expect "^workspace 1 inactive" "the pager sees workspace 1 leave"
expect "^closed A" "the taskbar drops A, which is on another workspace"
expect "^closed B" "the taskbar drops B"
expect_pixel 380 300 "0 0 0" "A is hidden on workspace 2"
expect_pixel 100 100 "0 0 0" "B is hidden on workspace 2"
mark
start_window C --title C --size 300x200 --color 0000cc
expect "^toplevel C activated" "the taskbar sees C active"
expect_pixel 100 100 "0 0 204" "C is shown on workspace 2"

# ---- back to workspace 1: C is hidden, B has the keyboard again ----
key F1
expect "^workspace 1 active" "the pager sees workspace 1 again"
expect "^closed C" "the taskbar drops C"
expect "^toplevel B activated" "B is listed again and gets the keyboard back"
expect_pixel 100 100 "204 0 0" "B is shown again"
expect_pixel 380 300 "0 170 0" "A is shown again"

# ---- move a window to another workspace ----
key F2
key F3                     # C (the window with the keyboard) goes to workspace 1
expect_pixel 100 100 "0 0 0" "C left workspace 2"
mark
key F1
expect "^toplevel C activated" "C is active on workspace 1"
expect_pixel 100 100 "0 0 204" "C is on workspace 1"

# ---- cycling reaches every window ----
key F5
expect_pixel 100 100 "0 170 0" "cycling brings A (the oldest) to the front"
expect "^toplevel A activated" "the taskbar sees A active"
key F5
expect_pixel 100 100 "204 0 0" "cycling brings B to the front"
key F5
expect_pixel 100 100 "0 0 204" "cycling brings C to the front: a full turn"

# ---- the taskbar minimizes and activates ----
say "minimize C"
expect "^toplevel C minimized" "the taskbar sees C minimized"
expect_pixel 100 100 "204 0 0" "C is gone and B is under it"
say "activate C"
expect "^toplevel C activated" "activate brings C back"
expect_pixel 100 100 "0 0 204" "C is shown again"
say "maximize B"
expect "^toplevel B maximized" "the taskbar maximizes B"
say "close B"
expect "^closed B" "the taskbar closes B"
wait_for "$dir/B.log" "closed" 30 || fail "B did not get the close request"

# ---- activate a window on another workspace: its workspace comes with it ----
key F2
expect_pixel 100 100 "0 0 0" "workspace 2 is empty"
ipc "set window.taskbar_all_workspaces 1"
expect "^toplevel A" "with taskbar_all_workspaces the taskbar lists A again"
python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "set window.taskbar_all_workspaces 2" >/dev/null 2>&1 && fail "taskbar_all_workspaces 2 should be refused"
say "activate A"
expect "^workspace 1 active" "activate switches to the workspace of the window"
expect "^toplevel A activated" "A is active"
expect_pixel 100 100 "0 170 0" "A is shown"

# ---- the pager asks for a workspace; next and previous do not wrap ----
ipc "set window.taskbar_all_workspaces 0"
say "workspace 3"
expect "^workspace 3 active" "the pager can switch"
expect "^closed A" "back to the shown workspace only: A is dropped"
expect_pixel 100 100 "0 0 0" "workspace 3 is empty"
key F6
expect "^workspace 4 active" "next workspace"
mark
key F6
refuse "^workspace" "next workspace on the last one does nothing"
key F7
expect "^workspace 3 active" "previous workspace"
key F1
key F7
refuse "^workspace" "previous workspace on the first one does nothing"

# ---- the notice: the name of the workspace in the middle of the screen for a moment ----
# (the box has the colour of the active title bar, 47 93 138 by default)
notice_shown() { # is that colour anywhere on the middle column?
	grim -t ppm "$dir/shot.ppm" || fail "grim"
	python3 -I - "$dir/shot.ppm" <<'PY'
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
width, height = (int(v) for v in parts[1].split())
x = width // 2
found = any(parts[3][(y * width + x) * 3:(y * width + x) * 3 + 3] == bytes((47, 93, 138))
            for y in range(height))
sys.exit(0 if found else 1)
PY
}
ipc "set workspace.2.name Web"
expect "^workspace Web " "the pager sees the new name of workspace 2"
for bad in "set workspace.0.name X" "set workspace.5.name X" "set workspace.1.nam X" \
	"set workspace.1.name" "set workspace.notice_ms -1" "set workspace.notice_ms 10001" \
	"set workspace.notice_ms x"; do
	python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$bad" >/dev/null 2>&1 && fail "'$bad' should be refused"
done
ipc "set workspace.notice_ms 1500"
key F2
notice_shown || fail "no notice after switching to workspace 2"
sleep 1.6
notice_shown && fail "the notice did not go away"
ipc "set workspace.notice_ms 0"
key F1
notice_shown && fail "a notice with workspace.notice_ms 0"

# ---- workspace.count: the last workspaces go and come back, their windows are not lost ----
# A and B are on workspace 1; take them to workspace 2 and leave them there
key F1
key F4 # the window with the keyboard goes to workspace 2
key F2
seen "^workspace Web active" || fail "workspace 2 is not shown"
ipc "bind F9 move-to-workspace 4"
key F9 # it goes to workspace 4
expect_pixel 100 100 "0 0 0" "nothing left on workspace 2"
mark
ipc "set workspace.count 2"
expect "activated" "the window of the removed workspace is on the last one, shown"
ipc "bind F9 workspace 4"
mark
key F9
refuse "^workspace" "a binding above the count does nothing"
key F6
refuse "^workspace" "next workspace on the new last one does nothing"
mark
ipc "set workspace.count 1"
expect "^workspace 1 active" "with one workspace, the first is shown"
expect_pixel 380 300 "0 170 0" "A is back on the only workspace"
mark
ipc "set workspace.count 4"
for name in Web 3 4; do
	expect "^workspace $name " "workspace $name comes back"
done
for bad in "set workspace.count 0" "set workspace.count 5" "set workspace.count x" "set workspace.count 2x"; do
	python3 -I "$ipc" "$dir/ede-compositor-wayland-0.sock" send "$bad" >/dev/null 2>&1 && fail "'$bad' should be refused"
done

# ---- the Super key alone runs its binding at the release, not when something came in between ----
send() { printf "%s\n" "$1" > "$dir/vinput.fifo"; sleep 0.3; }
ipc "bind Super_L exec touch $dir/tap"
send "key Super_L"
[ -e "$dir/tap" ] || fail "the Super key alone did not run its binding"
rm "$dir/tap"
send "keydown Super_L"
[ -e "$dir/tap" ] && fail "the Super key ran its binding before the release"
send "key a"
send "keyup Super_L"
[ -e "$dir/tap" ] && fail "Super+a ran the binding of the Super key alone"
send "keydown Super_L"
send "click"
send "keyup Super_L"
[ -e "$dir/tap" ] && fail "Super+click ran the binding of the Super key alone"

# ---- a window that is closed leaves the taskbar ----
say "close C"
expect "^closed C" "C leaves the taskbar"
kill -0 "$pid" 2>/dev/null || fail "the compositor died"
printf "quit\n" >&3
echo "workspaces: ok"
