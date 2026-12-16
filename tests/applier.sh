#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# End to end with the real applier of ede-core: two small databases (package defaults and a
# user's changes) go through ede-compositor-apply to the compositor, which then starts the
# desktop. Skipped (77) unless EDE_CORE_TOOLS names the directory with ede-db-build and
# ede-compositor-apply (the build directory tools/ of ede-core).
# usage: applier.sh PATH-TO-ede-compositor
set -eu
bin=$1
tools=${EDE_CORE_TOOLS:-}
if [ -z "$tools" ] || [ ! -x "$tools/ede-db-build" ] || [ ! -x "$tools/ede-compositor-apply" ]; then
	echo "skipped: set EDE_CORE_TOOLS to the tools directory of ede-core"; exit 77
fi

dir=$(mktemp -d)
chmod 700 "$dir"
pid=
cleanup() {
	[ -n "$pid" ] && kill "$pid" 2>/dev/null || true
	rm -rf "$dir"
}
trap cleanup EXIT

cat >"$dir/pkg.sql" <<'SQL'
INSERT INTO settings VALUES ('keyboard.layout','us'),('keyboard.repeat_rate','25'),('keyboard.repeat_delay','600');
INSERT INTO bindings VALUES ('Ctrl+Alt+F1','switch-vt','1'),('Alt+Button1','move-window','');
SQL
cat >"$dir/user.sql" <<'SQL'
INSERT INTO settings VALUES ('keyboard.layout','es'),('keyboard.repeat_rate','40'),('output.HEADLESS-1.scale','2');
INSERT INTO bindings VALUES ('Super+T','exec','foot --title "a b"'),('Alt+Button1','','');
SQL
"$tools/ede-db-build" "$dir/pkg.db" "$dir/pkg.sql"
"$tools/ede-db-build" "$dir/user.db" "$dir/user.sql"

cat >"$dir/applier" <<APPLIER
#!/bin/sh
exec "$tools/ede-compositor-apply" --package "$dir/pkg.db" --user "$dir/user.db"
APPLIER
chmod +x "$dir/applier"

export XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman
unset WAYLAND_DISPLAY DISPLAY
"$bin" --debug --timeout 30 --applier "$dir/applier" --ready-timeout 20 -- touch "$dir/desktop" >"$dir/log" 2>&1 &
pid=$!
i=0
until [ -e "$dir/desktop" ]; do
	i=$((i + 1))
	if [ "$i" -gt 100 ] || ! kill -0 "$pid" 2>/dev/null; then
		echo "FAIL: the desktop was not started"; cat "$dir/log"; exit 1
	fi
	sleep 0.1
done

fail() { echo "FAIL: $1"; cat "$dir/log"; exit 1; }
grep -q "IPC: set keyboard.layout es" "$dir/log" || fail "the user's layout did not arrive"
grep -q "IPC: set keyboard.repeat_rate 40" "$dir/log" || fail "the user's repeat rate did not arrive"
grep -q "IPC: set output.HEADLESS-1.scale 2" "$dir/log" || fail "the output scale did not arrive"
grep -q "IPC: set keyboard.repeat_delay 600" "$dir/log" || fail "the package's repeat delay did not arrive"
grep -q "IPC: bind Ctrl+Alt+F1 switch-vt 1" "$dir/log" || fail "the package binding did not arrive"
grep -q 'IPC: bind Super+T exec foot --title "a b"' "$dir/log" || fail "the user's binding did not arrive"
if grep -q "Alt+Button1" "$dir/log"; then fail "a hidden binding was sent"; fi
if grep -q "error" "$dir/log"; then fail "an error in the log"; fi
if grep -q "no .ready. in time" "$dir/log"; then fail "it waited for the timeout"; fi

kill -TERM "$pid"
wait "$pid" || fail "dirty exit"
pid=
echo "ok"
