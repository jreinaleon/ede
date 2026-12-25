#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# ede-web against local pages: loading, scripts, typing in a form, links, a
# download, a bookmark, going back, the history and a video. What it did is read from the server and from its files.
#   tools/test/web.sh PREFIX [SHOTS_DIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/gui.sh"
shots=${2:-}
port=${EDE_TEST_PORT:-8765}
unset http_proxy https_proxy HTTP_PROXY HTTPS_PROXY
gui_start "$1"
video=
if command -v gst-launch-1.0 >/dev/null; then
	video=$work/v.webm
	gst-launch-1.0 -q videotestsrc num-buffers=60 ! video/x-raw,framerate=30/1 ! vp8enc ! webmmux ! filesink location="$video"
fi
python3 -I "$here/web_server.py" "$port" $video >"$work/requests" 2>&1 &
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
for _ in $(seq 20); do # the first download of a run can take some seconds
	[ -z "$(find "$HOME" -name got.bin)" ] || break
	sleep 1
done
got=$(find "$HOME" -name got.bin | head -1)
check "a download is saved" test -n "$got"
check "and is whole" test "$(cat "${got:-/dev/null}")" = downloaded
gui "move 1008 66" click "sleep 1" # the star
check "the page is bookmarked" grep -q "127.0.0.1:$port/next" "$XDG_DATA_HOME/ede/web/bookmarks.tsv"
forms=$(grep -c 'shown=form' "$work/requests")
gui "move 21 66" click "sleep 3" # back
step 4
check "back goes to the page before" test "$(grep -c 'shown=form' "$work/requests")" -gt "$forms"
history=$XDG_DATA_HOME/ede/web/history.tsv
check "the history has the pages" grep -q "127.0.0.1:$port/next" "$history"
if [ -n "$video" ]; then
	kill "${gui_pids[-1]}" && sleep 1
	gui_run ede-web "http://127.0.0.1:$port/video"
	sleep 5
	step 5
	check "a video plays to its end" asked '/script?video=played'
else
	echo "skip  video: no gst-launch-1.0"
fi
if [ $failed -ne 0 ]; then
	cat "$work/requests" "$work/program.log" | tail -20
fi
exit $failed
