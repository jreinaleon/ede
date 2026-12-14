#!/bin/sh
# Build the original EDE 2.1 (X11, pekwm, FLTK 1.3, Jam) for reference.
# Uses the "master" branches of jreinaleon/ede-core (edelib 2.1) and
# jreinaleon/ede, which keep Jam/autotools plus the GCC 13 build fixes.
#
# Usage: sh build-ede21.sh [--deps]
#   --deps   install the build dependencies with apt (needs sudo)
# Environment: PREFIX (default ~/ede-legacy/ede21), WORK (default ~/ede-legacy/src)
set -e

PREFIX=${PREFIX:-$HOME/ede-legacy/ede21}
WORK=${WORK:-$HOME/ede-legacy/src}

if [ "$1" = "--deps" ]; then
	sudo apt-get install -y build-essential git jam pkg-config gettext \
		libfltk1.3-dev libx11-dev libxext-dev libxft-dev libxpm-dev \
		libxinerama-dev libxrandr-dev libxkbfile-dev libjpeg-dev libpng-dev \
		libdbus-1-dev libstartup-notification0-dev dbus-x11 xterm
fi

mkdir -p "$WORK" "$PREFIX"
for r in ede-core ede; do
	if [ ! -d "$WORK/$r-2.1/.git" ]; then
		git clone -b master "https://github.com/jreinaleon/$r.git" "$WORK/$r-2.1"
	fi
done

# 1. edelib 2.1 (static libraries). Jam without -j: parallel links race.
# The configure scripts only accept FLTK 1.3.0-1.3.9 (one digit after
# "1.3."); Debian 13 ships 1.3.11.
fix_fltk_check() {
	sed -i 's/"1\.3\."\[0123456789\]/"1.3."*/' configure
	! grep -q '"1\.3\."\[0123456789\]' configure
}

cd "$WORK/ede-core-2.1"
fix_fltk_check
./configure --prefix="$PREFIX" --disable-hal
jam
jam install

# 2. EDE 2.1
export PKG_CONFIG_PATH="$PREFIX/lib/pkgconfig" PATH="$PREFIX/bin:$PATH"
cd "$WORK/ede-2.1"
fix_fltk_check
./configure --prefix="$PREFIX" --with-edelib-path="$PREFIX" --disable-hal
# The HTML manual needs asciidoc (Python 2) and fails; everything else
# builds. A missing program still makes "jam -q install" below fail.
jam || echo "== jam: only the HTML manual is expected to fail =="
# The installer copies desktop icons into ~/Desktop: keep the real home clean.
mkdir -p "$WORK/fakehome"
HOME="$WORK/fakehome" jam -q install

echo "EDE 2.1 installed in $PREFIX (session: $PREFIX/bin/startede)"
