#!/usr/bin/env bash
# Build FLTK from EDE's branch of the fork (claude/accesskit-prototype of jreinaleon/fltk:
# FLTK master with EDE's Wayland changes and AccessKit). Used by build-all.sh and
# make-deb.sh; installing is left to the caller.
#
# Usage: tools/build-fltk.sh BUILD_DIR PREFIX
#   Sources go to BUILD_DIR/fltk-src, the build to BUILD_DIR/fltk; FLTK is
#   configured for PREFIX. Install with: cmake --install BUILD_DIR/fltk
#
# Environment: FLTK_REPO, FLTK_BRANCH (default: the fork and branch above).
# Needs cargo (Rust), which downloads the AccessKit crates.
set -euo pipefail

if [ $# -ne 2 ]; then
  sed -n '2,9p' "$0"
  exit 1
fi

build_dir=$1
prefix=$2
FLTK_REPO=${FLTK_REPO:-https://github.com/jreinaleon/fltk}
FLTK_BRANCH=${FLTK_BRANCH:-claude/accesskit-prototype}
fltk_src="$build_dir/fltk-src"

command -v cargo > /dev/null || { echo "build-fltk.sh: cargo is missing (apt install cargo)" >&2; exit 1; }

echo ">>> FLTK branch $FLTK_BRANCH of $FLTK_REPO"
rm -rf "$fltk_src"
mkdir -p "$build_dir"
git clone -q --depth 1 -b "$FLTK_BRANCH" "$FLTK_REPO" "$fltk_src"
git -C "$fltk_src" --no-pager log -1 --format='>>> FLTK commit %h %s'

# Shared libraries, so the panel and its applet modules use one FLTK; Wayland only (EDE has
# no X11 code), without OpenGL (unused)
cmake --fresh -S "$fltk_src" -B "$build_dir/fltk" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DFLTK_BUILD_SHARED_LIBS=ON -DCMAKE_POSITION_INDEPENDENT_CODE=ON -DFLTK_OPTION_ACCESSKIT=ON \
  -DFLTK_BACKEND_WAYLAND=ON -DFLTK_BACKEND_X11=OFF -DFLTK_BUILD_GL=OFF -DFLTK_USE_LIBDECOR_GTK=OFF \
  -DFLTK_BUILD_TEST=OFF -DFLTK_BUILD_EXAMPLES=OFF -DFLTK_BUILD_FLUID=OFF -DFLTK_BUILD_FLTK_OPTIONS=OFF
cmake --build "$build_dir/fltk"
