#!/bin/sh
# Build the EDE cloud test environment: dependencies, the patched FLTK, ede-core, ede-data,
# vinput, and the components given as arguments (repository names, e.g. ede-desktop).
#
#   tools/cloud/setup.sh ede-desktop ede-desktop-conf
#
# Run it again to pull and rebuild (FLTK is only built once; remove $EDE_CLOUD/build/fltk to
# rebuild it). Sources go to $EDE_CLOUD/src, builds to $EDE_CLOUD/build, everything is
# installed in $EDE_CLOUD/install. Takes about 10 minutes the first time, most of it FLTK.
set -eu

here=$(cd "$(dirname "$0")" && pwd)
. "$here/env.sh"
src="$EDE_CLOUD/src"
build="$EDE_CLOUD/build"
mkdir -p "$src" "$build" "$P" "$EDE_HOME/Desktop"

log() { printf '== %s\n' "$*"; }

# like tools/deps-build.txt, without the compositor and audio, plus what the tests use
# (grim for screenshots). This environment runs labwc (an older version than in the VM): it
# is for the frozen labwc session; the own compositor is tested in the VM ede-sid
log "apt dependencies"
sudo DEBIAN_FRONTEND=noninteractive apt-get update -qq >/dev/null
sudo DEBIAN_FRONTEND=noninteractive apt-get install -y -qq \
	build-essential cmake ninja-build pkg-config git dpkg-dev dbus-daemon labwc foot \
	swaylock swayidle wlopm xwayland xkb-data papirus-icon-theme \
	libdbus-1-dev libsdbus-c++-dev libpcre2-dev libpugixml-dev libfontconfig1-dev \
	libharfbuzz-dev libpango1.0-dev libcairo2-dev libjpeg-dev libpng-dev zlib1g-dev \
	wayland-protocols libwayland-dev libwayland-bin libxkbcommon-dev grim >/dev/null

fetch() {
	if [ -d "$src/$1/.git" ]; then
		git -C "$src/$1" pull -q --ff-only
	else
		git clone -q --depth 1 "https://github.com/jreinaleon/$1.git" "$src/$1"
	fi
}

log "FLTK (patched)"
fetch ede-fltk
if [ ! -x "$P/bin/fltk-config" ]; then
	"$src/ede-fltk/build-fltk.sh" "$build" "$P" > "$build/fltk.log" 2>&1 || {
		tail -20 "$build/fltk.log"; exit 1; }
	cmake --install "$build/fltk" >> "$build/fltk.log" 2>&1
fi

component() {
	log "$1"
	fetch "$1"
	cmake -S "$src/$1" -B "$build/$1" -G Ninja -DCMAKE_PREFIX_PATH="$P" \
		-DCMAKE_INSTALL_PREFIX="$P" > "$build/$1.log" 2>&1 &&
	cmake --build "$build/$1" >> "$build/$1.log" 2>&1 &&
	HOME="$EDE_HOME" cmake --install "$build/$1" >> "$build/$1.log" 2>&1 || {
		tail -20 "$build/$1.log"; exit 1; }
}

component ede-core
component ede-data
for c in "$@"; do
	component "$c"
done

log "vinput"
gen="$build/vinput"
mkdir -p "$gen"
for x in wlr-virtual-pointer-unstable-v1 virtual-keyboard-unstable-v1; do
	wayland-scanner client-header "$here/protocols/$x.xml" "$gen/$x-client-protocol.h"
	wayland-scanner private-code "$here/protocols/$x.xml" "$gen/$x-protocol.c"
done
cc -O2 -Wall -I"$gen" -o "$P/bin/vinput" "$here/vinput.c" \
	"$gen/wlr-virtual-pointer-unstable-v1-protocol.c" "$gen/virtual-keyboard-unstable-v1-protocol.c" \
	$(pkg-config --cflags --libs wayland-client xkbcommon)

log "done: . tools/cloud/env.sh && tools/cloud/start.sh"
