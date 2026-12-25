#!/usr/bin/env bash
# SPDX-FileCopyrightText: 2026 Jose Reina Leon
# SPDX-License-Identifier: GPL-2.0-or-later
# Inside tools/test/env.sh: builds everything, the compositor and vinput included, into PREFIX.
# ede-web is left out while WPE WebKit is not installed (tools/test/wpe.sh).
#   tools/test/env.sh run /opt/stonking /src/tools/test/build.sh [PREFIX]
set -euo pipefail
cd "$(dirname "$0")/../.."
prefix=${1:-/root/p}
export BUILD_DIR=${BUILD_DIR:-/root/build}
list=$(mktemp)
cat tools/repos.txt tools/repos-next.txt | grep -vE '^\s*(#|$)' >"$list"
if ! pkg-config --exists wpe-webkit-2.0; then
	sed -i '/^ede-web$/d' "$list"
fi
EDE_REPOS_FILE=$list tools/build-all.sh --prefix "$prefix" --src /root
rm -f "$list"

# vinput: the virtual mouse and keyboard of the tests
gen=$BUILD_DIR/vinput
mkdir -p "$gen"
protocols=()
for x in wlr-virtual-pointer-unstable-v1 virtual-keyboard-unstable-v1; do
	wayland-scanner client-header "tools/cloud/protocols/$x.xml" "$gen/$x-client-protocol.h"
	wayland-scanner private-code "tools/cloud/protocols/$x.xml" "$gen/$x-protocol.c"
	protocols+=("$gen/$x-protocol.c")
done
# shellcheck disable=SC2046
cc -O2 -Wall -I"$gen" -o /root/vinput tools/cloud/vinput.c "${protocols[@]}" $(pkg-config --cflags --libs wayland-client xkbcommon)
