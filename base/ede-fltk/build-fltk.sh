#!/usr/bin/env bash
# Build FLTK with the patches in patches/ (layer-shell for the Wayland panel and
# desktop, screen reader support). Used by build-ede.sh and make-deb.sh; installing is left to the caller.
#
# Usage: tools/build-fltk.sh BUILD_DIR PREFIX
#   Sources go to BUILD_DIR/fltk-src, the build to BUILD_DIR/fltk; FLTK is
#   configured for PREFIX. Install with: cmake --install BUILD_DIR/fltk
#
# Environment: FLTK_TAG (default: release-1.4.3).
set -euo pipefail

if [ $# -ne 2 ]; then
  sed -n '2,9p' "$0"
  exit 1
fi

build_dir=$1
prefix=$2
FLTK_TAG=${FLTK_TAG:-release-1.4.3}
fltk_repo=$(cd "$(dirname "$0")" && pwd)
fltk_src="$build_dir/fltk-src"

echo ">>> FLTK $FLTK_TAG with the patches in $fltk_repo/patches"
rm -rf "$fltk_src"
mkdir -p "$build_dir"
git clone -q --depth 1 -b "$FLTK_TAG" https://github.com/fltk/fltk "$fltk_src"
for p in "$fltk_repo"/patches/*.patch; do
  git -C "$fltk_src" -c user.name=build -c user.email=build@localhost am -q "$p"
done

# Screen reader support (patch 0010) needs cargo; CMake downloads accesskit-c and cargo its
# crates, so this step needs the network like the clone above.
# Shared libraries, so the panel and its applet modules use one FLTK; Wayland only (EDE has
# no X11 code), without OpenGL (unused)
cmake --fresh -S "$fltk_src" -B "$build_dir/fltk" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DFLTK_BUILD_SHARED_LIBS=ON -DCMAKE_POSITION_INDEPENDENT_CODE=ON \
  -DFLTK_BACKEND_WAYLAND=ON -DFLTK_BACKEND_X11=OFF -DFLTK_BUILD_GL=OFF -DFLTK_USE_LIBDECOR_GTK=OFF -DFLTK_OPTION_ACCESSKIT=ON \
  -DFLTK_BUILD_TEST=OFF -DFLTK_BUILD_EXAMPLES=OFF -DFLTK_BUILD_FLUID=OFF -DFLTK_BUILD_FLTK_OPTIONS=OFF
cmake --build "$build_dir/fltk"
