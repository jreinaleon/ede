# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Sourced by the tests that drive a program: a headless ede-compositor with a virtual mouse
# and keyboard, on a screen of 1280x720, with a disposable HOME.
#   gui_start PREFIX [LANG]    then $work, $HOME and $WAYLAND_DISPLAY are set
#   gui "move X Y" click "key Delete" "sleep 2" ...    vinput commands, or sleeps
#   shot FILE
gui_start() {
	local prefix
	prefix=$(cd "$1" && pwd)
	vinput=${EDE_VINPUT:-/root/vinput}
	work=$(mktemp -d)
	chmod 700 "$work"
	export HOME=$work/home XDG_CONFIG_HOME=$work/home/.config XDG_DATA_HOME=$work/home/.local/share
	export XDG_CACHE_HOME=$work/home/.cache XDG_RUNTIME_DIR=$work XDG_MENU_PREFIX=ede-
	export PATH=$prefix/bin:$PATH LD_LIBRARY_PATH=$prefix/lib:/usr/local/lib
	export XDG_DATA_DIRS=$prefix/share:/usr/share XDG_CONFIG_DIRS=$prefix/etc/xdg:/etc/xdg
	export LC_ALL=${2:-C.UTF-8}
	mkdir -p "$XDG_CONFIG_HOME"
	unset WAYLAND_DISPLAY DISPLAY
	gui_pids=()
	trap gui_stop EXIT
	WLR_BACKENDS=headless WLR_RENDERER=pixman ede-compositor --test-protocols >"$work/compositor.log" 2>&1 </dev/null &
	gui_pids+=($!)
	local i=0
	until [ -S "$work/wayland-0" ]; do
		i=$((i + 1))
		[ $i -le 50 ] || { echo "FAIL: the compositor did not start"; exit 1; }
		sleep 0.1
	done
	export WAYLAND_DISPLAY=wayland-0
	mkfifo "$work/input"
	"$vinput" "$work/input" 1280 720 >"$work/vinput.log" 2>&1 </dev/null &
	gui_pids+=($!)
	sleep 0.5
}
gui() {
	local c
	for c in "$@"; do
		case $c in
		sleep*) $c ;;
		*)
			echo "$c" >"$work/input"
			sleep 0.3
			;;
		esac
	done
	sleep 1
}
gui_run() { # starts a program that stop will end
	"$@" >>"$work/program.log" 2>&1 </dev/null &
	gui_pids+=($!)
	sleep 2
}
shot() { grim "$1"; }
gui_stop() {
	local p
	for p in "${gui_pids[@]}"; do kill "$p" 2>/dev/null; done
	rm -rf "$work"
}
