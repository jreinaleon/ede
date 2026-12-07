#!/usr/bin/env bash
# Build and install edelib and EDE with CMake.
#
# Usage: tools/build-ede.sh [--deps] [--tests] [--prefix DIR] [--list-deps]
#   --deps        install the build and runtime dependencies with apt (Debian 13)
#   --tests       run the edelib test suite before installing
#   --prefix DIR  installation prefix (default: /usr/local)
#   --list-deps   print the apt packages and exit
#
# Environment: EDELIB_SRC (default: edelib-2.1 next to this repository),
#              BUILD_DIR (default: build next to this repository).
# After installing, start the session from a text console with
# <prefix>/bin/startede-labwc.
set -euo pipefail

DEPS=(
  build-essential cmake ninja-build pkg-config git dpkg-dev
  labwc xwayland x11-utils xterm swaylock
  libfltk1.4-dev libdbus-1-dev libpcre2-dev
  libx11-dev libxext-dev libxfixes-dev libxft-dev libxinerama-dev
  libxcursor-dev libxrender-dev libxpm-dev libxkbfile-dev
  libfontconfig1-dev libharfbuzz-dev libpango1.0-dev
  libjpeg-dev libpng-dev zlib1g-dev libgl-dev libglu1-mesa-dev
  wayland-protocols libwayland-dev libdecor-0-dev libxkbcommon-dev
  libstartup-notification0-dev
)

ede_src=$(cd "$(dirname "$0")/.." && pwd)
src_parent=$(dirname "$ede_src")
EDELIB_SRC=${EDELIB_SRC:-$src_parent/edelib-2.1}
BUILD_DIR=${BUILD_DIR:-$src_parent/build}
prefix=/usr/local
deps=0
tests=0

while [ $# -gt 0 ]; do
  case $1 in
    --deps) deps=1 ;;
    --tests) tests=1 ;;
    --prefix) prefix=$2; shift ;;
    --list-deps) printf '%s\n' "${DEPS[@]}"; exit 0 ;;
    -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done

if [ ! -f "$EDELIB_SRC/CMakeLists.txt" ]; then
  echo "edelib sources not found in $EDELIB_SRC (set EDELIB_SRC)" >&2
  exit 1
fi

if [ "$deps" = 1 ]; then
  sudo apt-get install -y "${DEPS[@]}"
fi

# Use sudo for installing only when the prefix is not writable
mkdir -p "$prefix" 2>/dev/null || true
SUDO=""
[ -w "$prefix" ] || SUDO=sudo

echo ">>> edelib"
cmake -S "$EDELIB_SRC" -B "$BUILD_DIR/edelib" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix"
cmake --build "$BUILD_DIR/edelib"
if [ "$tests" = 1 ]; then
  ctest --test-dir "$BUILD_DIR/edelib" --output-on-failure
fi
$SUDO cmake --install "$BUILD_DIR/edelib"

echo ">>> ede"
export PKG_CONFIG_PATH="$prefix/lib/pkgconfig${PKG_CONFIG_PATH:+:$PKG_CONFIG_PATH}"
cmake -S "$ede_src" -B "$BUILD_DIR/ede" -G Ninja \
  -DCMAKE_BUILD_TYPE=Release -DCMAKE_INSTALL_PREFIX="$prefix" \
  -DCMAKE_PREFIX_PATH="$prefix"
# edelib is static and linked through pkg-config flags, so Ninja does not
# notice when it changes: always relink EDE from scratch
cmake --build "$BUILD_DIR/ede" --clean-first
$SUDO cmake --install "$BUILD_DIR/ede"

echo ">>> Done. Start the session from a text console with:"
echo "    $prefix/bin/startede-labwc"
