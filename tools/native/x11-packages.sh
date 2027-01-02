#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# List the installed packages that belong to X11 and what depends on each of them (EDE is
# Wayland only: such packages are accepted only when a dependency brings them). Also says
# whether an X server or XWayland is installed, which must never happen.
#
# Usage: tools/native/x11-packages.sh
set -euo pipefail

pattern='^(libx(11|cb|ext|render|i6|i-|fixes|randr|cursor|inerama|composite|damage|tst|ss|t6|mu|aw|au|dmcp|shmfence|xf86|pm|ft|v1|vmc|res|font|kbfile)|libsm(6|-)|libice(6|-)|libx11|x11-|xorg|xserver|xwayland|xinit|xterm|xvfb|xauth|xtrans)'
mapfile -t x11 < <(dpkg-query -W -f='${db:Status-Abbrev} ${Package}\n' | awk '$1 == "ii" { print $2 }' |
  grep -E "$pattern" | sort -u)

servers=$(printf '%s\n' "${x11[@]}" | grep -E '^(xwayland|xserver-xorg|xvfb)' || true)
echo "X server or XWayland installed: ${servers:-none}"
echo "X11 packages installed: ${#x11[@]}"
echo
echo "package <- installed packages outside this list that depend on it"
for p in "${x11[@]}"; do
  users=$(apt-cache rdepends --installed --no-suggests --no-recommends --no-conflicts \
      --no-breaks --no-replaces --no-enhances "$p" | sed -n '3,$p' | tr -d ' |' |
    { grep -vE "$pattern" || true; } | sort -u | paste -sd' ')
  echo "$p <- ${users:-(only other X11 packages)}"
done
