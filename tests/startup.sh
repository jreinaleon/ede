#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Startup test: the desktop program starts only after the applier says `ready`; with an
# applier that never says it, after --ready-timeout, on the safeguards.
# usage: startup.sh PATH-TO-ede-compositor PATH-TO-ipc_client.py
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

wait_for() { # file, seconds*10
	i=0
	until [ -e "$1" ]; do
		i=$((i + 1))
		if [ "$i" -gt "$2" ] || ! kill -0 "$pid" 2>/dev/null; then
			return 1
		fi
		sleep 0.1
	done
}

# 1. the applier sends its configuration and `ready`
cat >"$dir/applier" <<APPLIER
#!/bin/sh
exec python3 -I "$client" "$dir/ede-compositor-wayland-0.sock" apply
APPLIER
chmod +x "$dir/applier"
"$bin" --timeout 30 --applier "$dir/applier" --ready-timeout 20 -- touch "$dir/desktop-1" >"$dir/log" 2>&1 &
pid=$!
wait_for "$dir/desktop-1" 100 || { echo "FAIL: the desktop was not started after ready"; cat "$dir/log"; exit 1; }
grep -q "input on" "$dir/log" || { echo "FAIL: input was not turned on"; cat "$dir/log"; exit 1; }
if grep -q "no .ready. in time" "$dir/log"; then echo "FAIL: it waited for the timeout"; cat "$dir/log"; exit 1; fi
kill -TERM "$pid"; wait "$pid" || { echo "FAIL: dirty exit"; cat "$dir/log"; exit 1; }
pid=

# 2. an applier that never says `ready`: the safeguards take over after the timeout
"$bin" --timeout 30 --applier true --ready-timeout 1 -- touch "$dir/desktop-2" >"$dir/log2" 2>&1 &
pid=$!
[ ! -e "$dir/desktop-2" ] || { echo "FAIL: the desktop started at once"; exit 1; }
wait_for "$dir/desktop-2" 60 || { echo "FAIL: the desktop was not started after the timeout"; cat "$dir/log2"; exit 1; }
grep -q "no .ready. in time" "$dir/log2" || { echo "FAIL: no timeout message"; cat "$dir/log2"; exit 1; }
kill -TERM "$pid"; wait "$pid" || { echo "FAIL: dirty exit"; cat "$dir/log2"; exit 1; }
pid=

# 3. no applier at all: nothing to wait for
"$bin" --timeout 30 -- touch "$dir/desktop-3" >"$dir/log3" 2>&1 &
pid=$!
wait_for "$dir/desktop-3" 30 || { echo "FAIL: no desktop without applier"; cat "$dir/log3"; exit 1; }
kill -TERM "$pid"; wait "$pid" || { echo "FAIL: dirty exit"; cat "$dir/log3"; exit 1; }
pid=
echo "ok"
