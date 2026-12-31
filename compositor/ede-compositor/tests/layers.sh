#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# wlr-layer-shell and outputs, headless: two outputs, a panel with an exclusive zone and a
# popup on each, windows placed below the panel, a scale change, and 100 cycles of an
# output coming and going while the panel client is running. Exit 77 if a tool is missing.
# usage: layers.sh PATH-TO-ede-compositor PATH-TO-layer-client PATH-TO-ipc_client.py
set -eu
bin=$1
panel=$2
client=$3
for tool in foot grim python3; do
	command -v "$tool" >/dev/null 2>&1 || { echo "skipped: $tool not found"; exit 77; }
done

dir=$(mktemp -d)
chmod 700 "$dir"
pid=
cpid=
cleanup() {
	[ -n "$cpid" ] && kill "$cpid" 2>/dev/null || true
	[ -n "$pid" ] && kill "$pid" 2>/dev/null || true
	rm -rf "$dir"
}
trap cleanup EXIT
fail() { echo "FAIL: $1"; echo "--- compositor"; cat "$dir/log"; echo "--- panel"; cat "$dir/panel.log" 2>/dev/null; exit 1; }
wait_for() { # file, pattern, tenths of a second
	i=0
	until grep -q -- "$2" "$1" 2>/dev/null; do
		i=$((i + 1))
		[ "$i" -le "$3" ] || return 1
		kill -0 "$pid" 2>/dev/null || return 1
		sleep 0.1
	done
}

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman WLR_HEADLESS_OUTPUTS=2
unset WAYLAND_DISPLAY DISPLAY
sock="$dir/ede-compositor-wayland-0.sock"

"$bin" --debug --test-protocols --timeout 100 >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/log" "IPC on" 100 || fail "no IPC"
export WAYLAND_DISPLAY=wayland-0

# The outputs of the headless backend are numbered from the last: HEADLESS-2 is the first one (x = 0).
# A panel on each output: 30 px at the top, reserved, with a popup under it.
"$panel" --popup >"$dir/panel.log" 2>&1 &
cpid=$!
wait_for "$dir/panel.log" "popup HEADLESS-1" 50 || fail "the panel or its popup did not come up on both outputs"
grep -q "configured HEADLESS-2 1280x30" "$dir/panel.log" || fail "panel of the first output has the wrong size"
grep -q "popup HEADLESS-2 10 30 100x40" "$dir/panel.log" || fail "popup in the wrong place"
grep -q "output HEADLESS-2 usable area 0,30 1280x690" "$dir/log" || fail "the usable area does not leave the panel out"
grep -q "output HEADLESS-1 usable area 1280,30 1280x690" "$dir/log" || fail "second output: wrong usable area"

# A popup of a panel at the bottom that would go below it is moved up, above the panel and not
# over it: the compositor keeps popups inside what the panels leave free (the start menu covered
# its own button before). The popup is 40 high and asked for just under the panel, so it ends
# where the panel starts: y = -40 in the panel's own coordinates.
"$panel" --anchor bottom --height 30 --exclusive 30 --popup >"$dir/bottom.log" 2>&1 &
bpid=$!
wait_for "$dir/bottom.log" "popup HEADLESS-2 10 -40 100x40" 50 || fail "the popup of a bottom panel is not above the panel: $(grep popup "$dir/bottom.log" | tr "\n" ";")"
kill "$bpid" 2>/dev/null || true
wait "$bpid" 2>/dev/null || true

# The submenu of that popup, taller than it, would stick out below: it is kept in the same free
# area (690 high; the popup is at 650, so 100 of submenu start at 590, 60 above the popup).
"$panel" --anchor bottom --height 30 --exclusive 30 --submenu >"$dir/sub.log" 2>&1 &
spid=$!
wait_for "$dir/sub.log" "submenu HEADLESS-2 100 -60 100x100" 50 || fail "the submenu of a bottom panel is not inside the free area: $(grep submenu "$dir/sub.log" | tr "\n" ";")"
kill "$spid" 2>/dev/null || true
wait "$spid" 2>/dev/null || true

# A size of 0 asked for an axis that is not anchored to both edges is a protocol error: the
# client is disconnected and nobody gets the whole output (a panel as tall as the screen
# after a console switch: FLTK asked for 0x0 while it had no screen). A size of 0 along an
# axis anchored to both edges is fine and is checked above (the bar is 1280 wide).
"$panel" --anchor bottom --height 0 --exclusive 0 >"$dir/zero.log" 2>&1 || true
grep -q "size 0x0 with anchor 14 is invalid" "$dir/log" || fail "the invalid size was not reported"
kill -0 "$pid" 2>/dev/null || fail "the compositor did not survive an invalid layer surface"
grep -q "^configured" "$dir/zero.log" && fail "the invalid surface was configured"

# What is on screen: red bar, green popup, black below.
sleep 0.5
grim -o HEADLESS-2 -t ppm "$dir/one.ppm" || fail "grim"
python3 -I - "$dir/one.ppm" <<'PY' || fail "the pixels are not the panel and its popup"
import sys
data = open(sys.argv[1], "rb").read()
parts = data.split(b"\n", 3)
width, height = map(int, parts[1].split())
pixels = parts[3]
def at(x, y):
    i = (y * width + x) * 3
    return tuple(pixels[i:i + 3])
assert at(5, 5) == (255, 0, 0), at(5, 5)          # panel
assert at(20, 40) == (0, 255, 0), at(20, 40)      # popup (10..110, 30..70)
assert at(300, 300) == (0, 0, 0), at(300, 300)    # nothing there
PY

# A configure must not be answered with another one forever (a commit that only brings a
# buffer is not a reason to configure): a handful of lines, not hundreds.
[ "$(grep -c configured "$dir/panel.log")" -lt 20 ] || fail "the panel is configured over and over"

# A tooltip of a bottom panel that may only flip (as FLTK 1.5 asks): flipped, it still covers part
# of the panel, so it does not fit in the free area. It may then use the whole output, instead of
# being left below the edge of the screen: flipped, it starts 40 above its anchor, at y = -20.
"$panel" --anchor bottom --height 30 --exclusive 30 --tooltip >"$dir/tip.log" 2>&1 &
tpid=$!
wait_for "$dir/tip.log" "popup HEADLESS-2 10 -20 100x40" 50 || fail "the tooltip of a bottom panel is cut off: $(grep popup "$dir/tip.log" | tr "\n" ";")"
kill "$tpid" 2>/dev/null || true
wait "$tpid" 2>/dev/null || true

# A window opens below the panel, on the output with the cursor (the first); foot gets a
# server-side frame, so its client area starts 4 px in and 24 px down.
foot sleep 20 >/dev/null 2>&1 &
fpid=$!
wait_for "$dir/log" "toplevel placed at 4,54 on HEADLESS-2" 50 || { kill "$fpid" 2>/dev/null; fail "the window is not below the panel"; }
kill "$fpid" 2>/dev/null || true

# Scale 2: the panel is configured at half the width; back to 1.
python3 -I "$client" "$sock" send "set output.HEADLESS-2.scale 2" || fail "set scale"
wait_for "$dir/panel.log" "configured HEADLESS-2 640x30" 50 || fail "the panel did not follow the scale"
python3 -I "$client" "$sock" send "set output.HEADLESS-2.scale 1" || fail "set scale back"
python3 -I "$client" "$sock" send "set output.NOT-THERE.scale 2" || fail "scale of an output that is not there yet is kept"

# 100 times an output comes and goes with the panel running.
python3 -I "$client" "$sock" cycle 100 || fail "the output cycles"
kill -0 "$cpid" 2>/dev/null || fail "the panel client died during the cycles"
kill -0 "$pid" 2>/dev/null || fail "the compositor died during the cycles"
[ "$(grep -c "output HEADLESS-[0-9]* added" "$dir/log")" -ge 102 ] || fail "not all outputs were added"

# An output that goes while its panel has a popup open (the popup is shown before it goes).
"$panel" --popup-all --color 0000ff >"$dir/panel2.log" 2>&1 &
cpid2=$!
wait_for "$dir/panel2.log" "popup HEADLESS-1" 50 || fail "the second panel did not come up"
n=0
while [ "$n" -lt 20 ]; do
	n=$((n + 1))
	name=$(python3 -I "$client" "$sock" add) || fail "output-add"
	wait_for "$dir/panel2.log" "popup $name " 50 || fail "no popup on the new output $name"
	python3 -I "$client" "$sock" send "output-remove $name" || fail "output-remove $name"
done
kill -0 "$cpid2" 2>/dev/null || fail "the second panel client died"
kill -0 "$pid" 2>/dev/null || fail "the compositor died with popups open"
kill "$cpid2" 2>/dev/null || true

kill -TERM "$pid"
status=0
wait "$pid" || status=$?
pid=
[ "$status" -eq 0 ] || fail "dirty exit ($status)"
echo "ok"
