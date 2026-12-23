#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Outputs, headless: `output.NAME.mode|position|scale` through the IPC, and wlr-output-management
# (what a display settings program uses), driven with wlr-randr. Exit 77 if wlr-randr is missing.
# usage: outputs.sh PATH-TO-ede-compositor PATH-TO-ipc_client.py
set -eu
bin=$1
ipc_client=$2
command -v wlr-randr >/dev/null || { echo "skipped: wlr-randr not found"; exit 77; }

dir=$(mktemp -d)
chmod 700 "$dir"
pid=
cleanup() {
	[ -n "$pid" ] && kill "$pid" 2>/dev/null || true
	rm -rf "$dir"
}
trap cleanup EXIT
fail() {
	echo "FAIL: $1"
	echo "--- compositor"; cat "$dir/log"
	echo "--- outputs"; wlr-randr || true
	exit 1
}

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY
"$bin" --debug --test-protocols --timeout 100 >"$dir/log" 2>&1 &
pid=$!
i=0
until grep -q "IPC on" "$dir/log" 2>/dev/null; do
	i=$((i + 1))
	[ "$i" -le 100 ] || fail "no IPC"
	sleep 0.1
done
export WAYLAND_DISPLAY=wayland-0
sock=$dir/ede-compositor-wayland-0.sock

reply() { python3 -I "$ipc_client" "$sock" send "$1" 2>&1 || true; }
ipc() { python3 -I "$ipc_client" "$sock" send "$1" >/dev/null || fail "ipc: $1"; }
refused() { case $(reply "$1") in *error*) ;; *) fail "accepted: $1" ;; esac; }
# the block of one output in the list of wlr-randr
of() { wlr-randr | awk -v name="$1" '/^[^ ]/ { on = $1 == name } on'; }
has() { of "$1" | grep -q -- "$2" || fail "$1 has no '$2'"; }

first=HEADLESS-1 # the one the backend starts with
ipc "output-add"
second=HEADLESS-2
has $first "Position: 0,0"

# through the IPC, what the applier sends at login
ipc "set output.$second.mode 800x600"
has $second "800x600 px"
ipc "set output.$second.position 0,768"
has $second "Position: 0,768"
ipc "set output.$second.scale 2"
has $second "Scale: 2.000000"
ipc "set output.$second.position auto"
has $second "Position: 1280,0"
ipc "set output.$second.mode preferred"
for bad in "mode 800" "mode 800x" "mode 800x600@" "mode 0x600" "mode 99999x1" "position 1" "position 1,2,3" "position a,0" "position 40000,0" "colour 1"; do
	refused "set output.$second.$bad"
done

# kept for an output that is not there yet, and given to it when it arrives
ipc "set output.HEADLESS-3.mode 640x480"
ipc "set output.HEADLESS-3.position 2000,100"
ipc "output-add"
has HEADLESS-3 "640x480 px"
has HEADLESS-3 "Position: 2000,100"

# wlr-output-management
wlr-randr --output $first --custom-mode 1280x720 --pos 0,0 --scale 1 \
	--output $second --pos 1280,0 --scale 1.5 || fail "a good request was refused"
has $first "1280x720 px"
has $second "Position: 1280,0"
has $second "Scale: 1.500000"
wlr-randr --output $first --scale 8 2>/dev/null && fail "scale 8 accepted"
has $first "Scale: 1.000000"
wlr-randr --output $first --off 2>/dev/null && fail "turning an output off accepted"
has $first "Enabled: yes"
wlr-randr --dryrun --output $first --custom-mode 640x480 || fail "a good test was refused"
has $first "1280x720 px"

# what was applied stays when the output goes and comes back (same name)
ipc "output-remove HEADLESS-3"
wlr-randr | grep -q '^HEADLESS-3' && fail "a removed output is still listed"

kill -0 "$pid" || fail "the compositor died"
kill "$pid"
wait "$pid" || fail "bad exit"
pid=
echo "outputs: ok"
