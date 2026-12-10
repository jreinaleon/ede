#!/usr/bin/env bash
# Build a Debian package of edelib and EDE installed under /opt/ede.
#
# Usage: tools/make-deb.sh [--out DIR]
#   --out DIR   where to write the .deb (default: the current directory)
#
# Environment: EDELIB_SRC (default: edelib-2.1 next to this repository),
#              BUILD_DIR (default: build-deb next to this repository).
# Needs the build dependencies (tools/build-ede.sh --list-deps) and dpkg-dev.
#
# The package installs everything under /opt/ede (edelib, and FLTK with the patches in
# ede-fltk/patches, as shared libraries), a /usr/bin/startede-labwc link and a
# wayland-sessions entry so display managers offer an "EDE" session.
set -euo pipefail

PREFIX=/opt/ede

ede_src=$(cd "$(dirname "$0")/.." && pwd)
src_parent=$(dirname "$ede_src")
EDELIB_SRC=${EDELIB_SRC:-$src_parent/edelib-2.1}
BUILD_DIR=${BUILD_DIR:-$src_parent/build-deb}
out=$PWD

while [ $# -gt 0 ]; do
  case $1 in
    --out) out=$(mkdir -p "$2" && cd "$2" && pwd); shift ;;
    -h|--help) sed -n '2,13p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done

if [ ! -f "$EDELIB_SRC/CMakeLists.txt" ]; then
  echo "edelib sources not found in $EDELIB_SRC (set EDELIB_SRC)" >&2
  exit 1
fi

version=$(sed -n 's/^project(EDE VERSION \([0-9.]*\).*/\1/p' "$ede_src/CMakeLists.txt")
arch=$(dpkg --print-architecture)
stage=$BUILD_DIR/stage
rm -rf "$stage"

# FLTK with EDE's patches: built against a private root, only its shared libraries go
# into the package; programs find them in $PREFIX/lib through their RPATH
fltk_root=$BUILD_DIR/fltk-root
rm -rf "$fltk_root"
"$ede_src/ede-fltk/build-fltk.sh" "$BUILD_DIR" "$fltk_root"
cmake --install "$BUILD_DIR/fltk" >/dev/null
mkdir -p "$stage$PREFIX/lib"
cp -a "$fltk_root"/lib/libfltk*.so.* "$stage$PREFIX/lib/"
RPATH_ARGS=(-DCMAKE_INSTALL_RPATH="$PREFIX/lib")

echo ">>> edelib"
cmake -S "$EDELIB_SRC" -B "$BUILD_DIR/edelib" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=$PREFIX -DEDELIB_BUILD_TESTS=OFF -DEDELIB_BUILD_EXAMPLES=OFF \
  -DCMAKE_PREFIX_PATH="$fltk_root" "${RPATH_ARGS[@]}"
cmake --build "$BUILD_DIR/edelib"
# EDE is built against a private copy of edelib, which is also the one that goes into the package
rm -rf "$BUILD_DIR/edelib-root"
DESTDIR="$BUILD_DIR/edelib-root" cmake --install "$BUILD_DIR/edelib"
DESTDIR="$stage" cmake --install "$BUILD_DIR/edelib"

echo ">>> ede"
edelib_root=$BUILD_DIR/edelib-root$PREFIX
# the .pc files carry the final prefix; make them point at the private copy
sed -i "s|^prefix=.*|prefix=$edelib_root|" "$edelib_root"/lib/pkgconfig/*.pc
export PKG_CONFIG_PATH="$edelib_root/lib/pkgconfig"
cmake -S "$ede_src" -B "$BUILD_DIR/ede" -G Ninja -DCMAKE_BUILD_TYPE=Release \
  -DCMAKE_INSTALL_PREFIX=$PREFIX -DCMAKE_PREFIX_PATH="$edelib_root;$fltk_root" "${RPATH_ARGS[@]}"
cmake --build "$BUILD_DIR/ede" --clean-first
# with DESTDIR set, the install does not copy desktop links into ~/Desktop
DESTDIR="$stage" cmake --install "$BUILD_DIR/ede"

# headers, CMake packages, pkg-config files and the .so links are only needed to build
# (a later ede-dev package); the shared libraries themselves stay
rm -rf "$stage$PREFIX/include" "$stage$PREFIX/lib/pkgconfig" "$stage$PREFIX/lib/cmake"
find "$stage$PREFIX/lib" -maxdepth 1 -name '*.so' -type l -delete

# session entry for display managers and a command in the default PATH
mkdir -p "$stage/usr/share/wayland-sessions" "$stage/usr/bin"
cat > "$stage/usr/share/wayland-sessions/ede.desktop" <<EOF
[Desktop Entry]
Name=EDE
Comment=Equinox Desktop Environment on the labwc compositor
Exec=$PREFIX/bin/startede-labwc
Type=Application
DesktopNames=EDE
EOF
ln -s "$PREFIX/bin/startede-labwc" "$stage/usr/bin/startede-labwc"

# shared library dependencies of every ELF file in the package
elfs=$(find "$stage" -type f -exec sh -c 'head -c 4 "$1" | grep -q "ELF" && echo "$1"' _ {} \;)
shlib_dir=$BUILD_DIR/shlibdeps
rm -rf "$shlib_dir" && mkdir -p "$shlib_dir/debian"
printf 'Source: ede\n\nPackage: ede\nArchitecture: any\n' > "$shlib_dir/debian/control"
# shellcheck disable=SC2086
# --ignore-missing-info: a library built by hand (e.g. FLTK in /usr/local) has no package to depend on
# -l: the FLTK libraries are part of the package itself
shlibs=$(cd "$shlib_dir" && dpkg-shlibdeps --ignore-missing-info -l"$stage$PREFIX/lib" -O $elfs | sed -n 's/^shlibs:Depends=//p')

mkdir -p "$stage/DEBIAN"
cat > "$stage/DEBIAN/control" <<EOF
Package: ede
Version: $version
Architecture: $arch
Maintainer: Jose Reina Leon <jreinaleon@gmail.com>
Installed-Size: $(du -sk --exclude=DEBIAN "$stage" | cut -f1)
Depends: $shlibs, labwc (>= 0.8), xkb-data
Recommends: papirus-icon-theme, swaylock, swayidle, wlopm, foot | xterm, dbus-user-session, pipewire-audio | pulseaudio-utils, pavucontrol, xwayland
Section: x11
Priority: optional
Homepage: https://github.com/jreinaleon/ede
Description: Equinox Desktop Environment (EDE) on Wayland
 EDE is a small desktop environment built with FLTK: desktop, panel with
 applets, start menu, notifications and configuration tools. This build runs
 on the labwc Wayland compositor as native Wayland clients (panel and desktop
 are layer-shell surfaces); xwayland is only needed for X11 applications.
 .
 Everything is installed under /opt/ede; start the session from a display
 manager ("EDE") or a text console with startede-labwc.
EOF

deb="$out/ede_${version}_${arch}.deb"
dpkg-deb --build --root-owner-group "$stage" "$deb"
echo ">>> $deb"
