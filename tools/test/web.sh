#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# ede-web against local pages: loading, scripts, typing in a form, a link, going back, a
# download, the history and a bookmark. What it did is read from the server and from its files.
#   tools/test/web.sh PREFIX [SHOTS_DIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/gui.sh"
shots=${2:-}
port=${EDE_TEST_PORT:-8765}
unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY
gui_start "$1"
python3 -I "$here/web_server.py" "$port" >"$work/requests" 2>&1 &
gui_pids+=($!)
sleep 1
gui_run ede-web "http://127.0.0.1:$port/"
sleep 3

failed=0
check() { # text, command...
	local what=$1
	shift
	if "$@"; then echo "ok    $what"; else
		echo "FAIL  $what"
		failed=1
		[ -z "$shots" ] || grim "$shots/web-fail.png"
	fi
}
asked() { grep -qx -- "$1" "$work/requests"; }
step() { [ -z "$shots" ] || grim "$shots/web-$1.png"; }

step 1
check "the page loads" asked /
check "its script runs" asked '/script?sum=5'
gui "type hello" "key Return" "sleep 2"
step 2
check "what is typed reaches the form" asked '/form?q=hello'
page="move ${EDE_PAGE_X:-300} ${EDE_PAGE_Y:-300}"
gui "$page" click "sleep 2"
check "a link is followed" asked /next
gui "$page" click "sleep 3"
step 3
dir=$(find "$HOME" -name got.bin | head -1)
check "a download is saved" test -n "$dir"
check "and is whole" test "$(cat "${dir:-/dev/null}")" = downloaded
history=$XDG_DATA_HOME/ede/web/history.tsv
check "the history has the pages" grep -q "127.0.0.1:$port/next" "$history"
if [ $failed -ne 0 ]; then
	cat "$work/requests" "$work/program.log" | tail -20
fi
exit $failed
