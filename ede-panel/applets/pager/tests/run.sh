#!/bin/sh
# Test WaylandWorkspaces.cpp against a mock compositor that offers only
# ext_workspace_manager_v1 with three workspaces: list, active one, activate.
# Usage: ede-panel/applets/pager/tests/run.sh  (needs FLTK, wayland-scanner,
# wayland-client/-server and an installed edelib found by pkg-config; for the
# EDE prefix: PKG_CONFIG_PATH=<prefix>/lib/pkgconfig)
set -e
here=$(cd "$(dirname "$0")" && pwd)
pager=$(dirname "$here")
tmp=$(mktemp -d)
trap 'kill $mock 2>/dev/null; rm -rf "$tmp"' EXIT
xml="$pager/protocols/ext-workspace-v1.xml"

cd "$tmp"
wayland-scanner server-header "$xml" ws-server.h
wayland-scanner client-header "$xml" ext-workspace-v1-client-protocol.h
wayland-scanner private-code "$xml" ws-protocol.c
cc -c ws-protocol.c $(pkg-config --cflags wayland-client)
cc "$here/ext-workspace-mock.c" ws-protocol.o -I. -o mock $(pkg-config --cflags --libs wayland-server)
c++ -std=c++20 -DEDE_HAVE_EXT_WORKSPACE -I. -I"$pager" $(pkg-config --cflags edelib) \
    "$here/workspaces-test.cpp" "$pager/WaylandWorkspaces.cpp" ws-protocol.o -o test \
    $(pkg-config --libs edelib) $(fltk-config --cxxflags --ldflags) -lwayland-client

export XDG_RUNTIME_DIR="$tmp"
./mock 2>/dev/null & mock=$!
sleep 0.5
WAYLAND_DISPLAY=wl-mock ./test
