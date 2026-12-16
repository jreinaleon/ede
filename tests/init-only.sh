#!/bin/sh
# SPDX-License-Identifier: GPL-2.0-or-later
# Backend, renderer and scene come up and go down. Uses its own XDG_RUNTIME_DIR for the socket.
# usage: init-only.sh PATH-TO-ede-compositor
set -eu
dir=$(mktemp -d)
chmod 700 "$dir"
trap 'rm -rf "$dir"' EXIT
XDG_RUNTIME_DIR=$dir WLR_BACKENDS=headless WLR_RENDERER=pixman "$1" --init-only
