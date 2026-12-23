#!/bin/sh
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
#
# Runs "$@" with a gnome-keyring of its own: a private session bus, a temporary home and an
# unlocked keyring, so that the user's passwords are never touched. Exit 77: not possible here.
command -v gnome-keyring-daemon >/dev/null 2>&1 || exit 77
command -v dbus-run-session >/dev/null 2>&1 || exit 77

if [ "$1" != "--inside" ]; then
    home=$(mktemp -d) || exit 1
    mkdir -m 700 "$home/runtime" "$home/data" "$home/config"
    env -u DISPLAY -u WAYLAND_DISPLAY -u DBUS_SESSION_BUS_ADDRESS \
        HOME="$home" XDG_RUNTIME_DIR="$home/runtime" XDG_DATA_HOME="$home/data" \
        XDG_CONFIG_HOME="$home/config" dbus-run-session -- "$0" --inside "$@"
    status=$?
    rm -rf "$home"
    exit $status
fi
shift
printf 'test' | gnome-keyring-daemon --unlock --components=secrets >/dev/null || exit 1
"$@"
