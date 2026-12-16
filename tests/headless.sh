#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Headless test: starts the compositor with foot, takes a screenshot with grim and checks
# that the window was mapped and drawn. Exit 77 (skipped by ctest) if a tool is missing.
# usage: headless.sh PATH-TO-ede-compositor
set -eu

bin=$1
for tool in foot grim python3; do
	command -v "$tool" >/dev/null 2>&1 || { echo "skipped: $tool not found"; exit 77; }
done

dir=$(mktemp -d)
chmod 700 "$dir"
pid=
cleanup() {
	[ -n "$pid" ] && kill "$pid" 2>/dev/null || true
	rm -rf "$dir"
}
trap cleanup EXIT

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY

"$bin" --test-protocols --timeout 60 -- foot sleep 30 >"$dir/log" 2>&1 &
pid=$!

# Wait (up to 10 s) for the window to be mapped.
i=0
until grep -q "toplevel mapped" "$dir/log" 2>/dev/null; do
	i=$((i + 1))
	if [ "$i" -gt 100 ] || ! kill -0 "$pid" 2>/dev/null; then
		echo "FAIL: no window was mapped"; cat "$dir/log"; exit 1
	fi
	sleep 0.1
done
sleep 1 # let foot draw its first frame

export WAYLAND_DISPLAY=wayland-0
grim -t ppm "$dir/shot.ppm" || { echo "FAIL: grim"; cat "$dir/log"; exit 1; }
python3 -I - "$dir/shot.ppm" <<'PY' || { echo "FAIL: the screenshot is all black"; exit 1; }
import sys
data = open(sys.argv[1], "rb").read()
header_end = 0
for _ in range(3):  # P6, "W H", maxval
    header_end = data.index(b"\n", header_end) + 1
sys.exit(0 if any(data[header_end:]) else 1)
PY

# Clean exit on SIGTERM (ASan/UBSan make a dirty one fail).
kill -TERM "$pid"
status=0
wait "$pid" || status=$?
pid=
if [ "$status" -ne 0 ]; then
	echo "FAIL: the compositor exited with $status"; cat "$dir/log"; exit 1
fi
echo "ok"
