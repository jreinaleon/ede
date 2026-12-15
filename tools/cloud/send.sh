#!/bin/sh
# Send vinput commands, separated by \n, then wait (seconds, default 1):
#
#   tools/cloud/send.sh 'move 300 300\nclick right' 1.5
#
# Commands: move X Y, click [right|middle], dclick, press, release, wheel N, key NAME,
# type TEXT (see vinput.c). Gives up after 5 s if vinput is not reading.
here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"
timeout 5 sh -c 'printf "%b\n" "$1" > "$2"' sh "$1" "$VINPUT_FIFO" || echo "send.sh: vinput is not running (tools/cloud/start.sh)" >&2
sleep "${2:-1}"
