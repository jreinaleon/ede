#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# IPC test: a client sends good and bad commands to the socket and checks every reply;
# then `exit` ends the compositor cleanly (ASan/UBSan make a dirty exit fail).
# usage: ipc.sh PATH-TO-ede-compositor PATH-TO-ipc_client.py
set -eu
bin=$1
client=$2
command -v python3 >/dev/null 2>&1 || { echo "skipped: python3 not found"; exit 77; }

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

"$bin" --timeout 60 >"$dir/log" 2>&1 &
pid=$!
i=0
until [ -S "$dir/ede-compositor-wayland-0.sock" ]; do
	i=$((i + 1))
	if [ "$i" -gt 100 ] || ! kill -0 "$pid" 2>/dev/null; then
		echo "FAIL: no IPC socket"; cat "$dir/log"; exit 1
	fi
	sleep 0.1
done

python3 -I "$client" "$dir/ede-compositor-wayland-0.sock" check || { echo "FAIL: IPC client"; cat "$dir/log"; exit 1; }

status=0
wait "$pid" || status=$?
pid=
if [ "$status" -ne 0 ]; then
	echo "FAIL: the compositor exited with $status"; cat "$dir/log"; exit 1
fi
[ ! -e "$dir/ede-compositor-wayland-0.sock" ] || { echo "FAIL: socket left behind"; exit 1; }
echo "ok"
