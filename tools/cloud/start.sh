#!/bin/sh
# Start (or restart) labwc headless, vinput and, if given, a program with its arguments:
#
#   tools/cloud/start.sh ede-desktop
#
# Output 1280x720, software rendering. Everything runs with HOME=$EDE_HOME, in its own
# session (setsid) and with a time limit, so it survives the shell that started it. Logs in
# $EDE_CLOUD/log. Screenshots: grim file.png. Input: tools/cloud/send.sh.
set -u

here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"
logs="$EDE_CLOUD/log"
mkdir -p "$logs" "$EDE_HOME/Desktop"
limit=${EDE_CLOUD_LIMIT:-3600}

pkill -x vinput; pkill -x labwc
[ $# -gt 0 ] && pkill -x "$(basename "$1")"
sleep 0.5
rm -f "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY.lock"
[ -p "$VINPUT_FIFO" ] || { rm -f "$VINPUT_FIFO"; mkfifo "$VINPUT_FIFO"; }

env -u WAYLAND_DISPLAY -u DISPLAY HOME="$EDE_HOME" WLR_BACKENDS=headless WLR_RENDERER=pixman \
	WLR_LIBINPUT_NO_DEVICES=1 setsid timeout "$limit" labwc > "$logs/labwc.log" 2>&1 &
i=0
while [ ! -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] && [ $i -lt 50 ]; do sleep 0.1; i=$((i + 1)); done
[ -S "$XDG_RUNTIME_DIR/$WAYLAND_DISPLAY" ] || { echo "labwc did not start:"; tail "$logs/labwc.log"; exit 1; }

HOME="$EDE_HOME" setsid timeout "$limit" vinput "$VINPUT_FIFO" > "$logs/vinput.log" 2>&1 &

if [ $# -gt 0 ]; then
	HOME="$EDE_HOME" setsid timeout "$limit" dbus-run-session -- "$@" > "$logs/$(basename "$1").log" 2>&1 &
	sleep 2
fi
echo "running: labwc, vinput${1:+, $1}; logs in $logs"
