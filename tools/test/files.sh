#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# ede-files driven with the mouse and keyboard: deleting and moving must not lose what a link
# points to, nor what was moved (pending-tests 6.49 and 6.53). The clicks are at fixed places of
# the first window on a 1280x720 screen with the default theme and English texts.
#   tools/test/files.sh PREFIX [SHOTS_DIR]
set -eu
here=$(cd "$(dirname "$0")" && pwd)
. "$here/gui.sh"
shots=${2:-}
gui_start "$1"
t=$work/t
mkdir -p "$t/keep" "$t/tree/sub" "$t/dest" "$t/src/inner"
echo precious >"$t/keep/precious"
echo a >"$t/tree/sub/file"
echo data >"$t/src/inner/data"
echo top >"$t/src/top"
ln -s "$t/keep" "$t/tree/sub/link"
ln -s "$t/keep" "$t/shortcut"
gui_run ede-files "$t"

failed=0
check() { # text, command...
	local what=$1
	shift
	if "$@"; then echo "ok    $what"; else
		echo "FAIL  $what"
		failed=1
		[ -z "$shots" ] || grim "$shots/files-fail.png"
	fi
}
confirm="move 376 256" # the "Delete" button of the question

# rows: .. 157, dest 175, keep 193, shortcut 211, src 229, tree 247
gui "move 300 300" "sleep 1" "move 40 247" click "sleep 1" "key Delete" "sleep 1" "$confirm" click
check "a folder with a link inside is deleted" test ! -e "$t/tree"
check "what the link pointed to is still there" test -f "$t/keep/precious"
gui "move 45 211" click "key Delete" "$confirm" click
check "a link is deleted alone" test ! -L "$t/shortcut" -a -f "$t/keep/precious"
gui "move 31 157" click "key Delete"
check "Delete on '..' does nothing" test -d "$t/keep" -a -d "$t/src" -a -d "$t/dest"
# rows now: .. 157, dest 175, keep 193, src 211. Edit > Cut, open dest, Edit > Paste
gui "move 30 211" click "move 58 38" click "move 56 63" click "move 40 175" dclick "sleep 1" \
	"move 58 38" click "move 62 99" click "sleep 1"
check "a moved folder arrives whole" test -f "$t/dest/src/top" -a -f "$t/dest/src/inner/data"
check "and is gone from where it was" test ! -e "$t/src"
[ -z "$shots" ] || grim "$shots/files-end.png"
exit $failed
