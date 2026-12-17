#!/usr/bin/env bash
# Build the Debian package "ede" from the repositories (tools/repos.txt and, for the EDE
# compositor, tools/repos-next.txt), installed under /opt/ede.
#
# Usage: tools/make-deb.sh [--deps] [--out DIR] [--src DIR] [--version V] [--no-namespace]
#   --deps          install the build dependencies with apt first (Debian sid)
#   --out DIR       where to write the .deb (default: the current directory)
#   --src DIR       where the repositories are (default: the directory that holds this one);
#                   missing ones are cloned, as build-all.sh does
#   --version V     package version (default: 3.0.0~git<date>)
#   --no-namespace  build straight into /opt/ede (must be writable) instead of a private one
#
# Environment: BUILD_DIR (default: <src>/build-deb), FLTK_TAG (see ede-fltk/build-fltk.sh).
# Needs the build dependencies (tools/make-deb.sh --deps), dpkg-dev and, for the default
# mode, unprivileged user namespaces (the Debian default).
#
# How: everything is built with the prefix /opt/ede (the database path, the RPATH of the
# programs and the paths in the session scripts are made from it), but into a private place:
# a user and mount namespace where /opt is an empty tmpfs, so no root is needed and nothing
# touches the system. What is installed there is copied into the package. The patched FLTK
# (ede-fltk) is built here, never at install time, and goes to /opt/ede/lib: the programs find
# it through their RPATH and it does not clash with the system's libfltk1.4 (decision of
# 2026-12-11; when Debian ships an FLTK with the patches the package depends on that instead).
#
# The package is for Debian sid (ede-compositor needs wlroots 0.20). It carries the session
# of the EDE compositor and the one of labwc, as two entries of wayland-sessions.
set -euo pipefail

PREFIX=/opt/ede
meta=$(cd "$(dirname "$0")/.." && pwd)
src=$(dirname "$meta")
out=$PWD
version=
deps=0
namespace=1

# Build dependencies of everything, the compositor included (build-all.sh --deps knows the
# Debian 13 part; these are for sid)
DEPS=(
  build-essential cmake ninja-build pkg-config git dpkg-dev dbus-daemon
  libwlroots-0.20-dev libwayland-dev libwayland-bin wayland-protocols libxkbcommon-dev
  libinput-dev libpixman-1-dev libfcft-dev libsqlite3-dev
  libdbus-1-dev libsystemd-dev libpcre2-dev libpugixml-dev
  libfontconfig1-dev libharfbuzz-dev libpango1.0-dev libcairo2-dev
  libjpeg-dev libpng-dev zlib1g-dev
)

# What the session needs at run time and the package cannot find out by itself
DEPENDS_EXTRA="polkitd, xkb-data"
RECOMMENDS="foot | xterm, papirus-icon-theme, swaylock, swayidle, dbus-user-session, pipewire-audio | pulseaudio-utils, pavucontrol, adwaita-icon-theme"
SUGGESTS="labwc (>= 0.8.3), xwayland"

while [ $# -gt 0 ]; do
  case $1 in
    --deps) deps=1 ;;
    --out) out=$(mkdir -p "$2" && cd "$2" && pwd); shift ;;
    --src) src=$(cd "$2" && pwd); shift ;;
    --version) version=$2; shift ;;
    --no-namespace) namespace=0 ;;
    --inside) inside=1 ;;
    -h|--help) sed -n '2,12p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done
inside=${inside:-0}
BUILD_DIR=${BUILD_DIR:-$src/build-deb}
version=${version:-3.0.0~git$(date +%Y%m%d)}
arch=$(dpkg --print-architecture)
stage=$BUILD_DIR/stage
export BUILD_DIR

if [ "$deps" = 1 ]; then
  sudo apt-get install -y "${DEPS[@]}"
fi

# ------------------------------------------------------------ phase 1: build into /opt/ede
if [ "$inside" = 0 ]; then
  rm -rf "$stage"
  mkdir -p "$BUILD_DIR" "$stage"
  if [ "$namespace" = 1 ]; then
    if ! unshare --user --map-root-user --mount true 2>/dev/null; then
      echo "make-deb.sh: unprivileged user namespaces are not available; use --no-namespace with a writable $PREFIX" >&2
      exit 1
    fi
    # /opt becomes an empty tmpfs of this namespace; the build installs into it and copies
    # the result out before the namespace goes away
    unshare --user --map-root-user --mount bash -c '
      set -euo pipefail
      mount -t tmpfs tmpfs /opt
      mkdir -p /opt/ede
      exec "$0" --inside "$@"
    ' "$0" --src "$src" --out "$out" --version "$version"
  else
    [ -w "$(dirname "$PREFIX")" ] || { echo "make-deb.sh: $PREFIX is not writable" >&2; exit 1; }
    mkdir -p "$PREFIX"
    "$0" --inside --src "$src" --out "$out" --version "$version"
  fi
  # phase 1 left the tree in $stage/opt/ede; now the package
else
  echo ">>> building into $PREFIX"
  # some components copy files into ~/Desktop when they install: not into the real home
  export HOME=$BUILD_DIR/home
  mkdir -p "$HOME"
  "$meta/tools/build-all.sh" --prefix "$PREFIX" --src "$src"
  EDE_REPOS_FILE="$meta/tools/repos-next.txt" "$meta/tools/build-all.sh" --prefix "$PREFIX" --src "$src" --only ede-compositor
  mkdir -p "$stage$PREFIX"
  cp -a "$PREFIX/." "$stage$PREFIX/"
  exit 0
fi

# ------------------------------------------------------------ phase 2: the package
echo ">>> package"
tree=$stage$PREFIX

# headers, CMake packages, pkg-config files and the .so links are only needed to build (a later
# ede-dev package); the shared libraries themselves stay
rm -rf "$tree/include" "$tree/lib/pkgconfig" "$tree/lib/cmake" "$tree/share/man"
find "$tree/lib" -maxdepth 1 \( -name '*.so' -type l -o -name '*.a' \) -delete 2>/dev/null || true
# FLTK's own tools and data are not needed at run time
rm -f "$tree/bin/fltk-config" "$tree/bin/fluid" "$tree/bin/fltk-options"
rm -rf "$tree/share/fltk" "$tree/share/doc/fltk" "$tree/share/applications/fluid.desktop"

# entries for display managers and commands in the default PATH
mkdir -p "$stage/usr/share/wayland-sessions" "$stage/usr/bin"
for f in ede.desktop ede-labwc.desktop; do
  [ -f "$tree/share/wayland-sessions/$f" ] || { echo "make-deb.sh: $f was not installed by ede-session" >&2; exit 1; }
  mv "$tree/share/wayland-sessions/$f" "$stage/usr/share/wayland-sessions/$f"
done
rmdir "$tree/share/wayland-sessions" 2>/dev/null || true
for c in startede-compositor startede-labwc; do
  [ -x "$tree/bin/$c" ] || { echo "make-deb.sh: $c was not installed by ede-session" >&2; exit 1; }
  ln -s "$PREFIX/bin/$c" "$stage/usr/bin/$c"
done

# shared library dependencies of every ELF file in the package
elfs=$(find "$stage" -type f -exec sh -c 'head -c 4 "$1" | grep -q "ELF" && echo "$1"' _ {} \;)
shlib_dir=$BUILD_DIR/shlibdeps
rm -rf "$shlib_dir" && mkdir -p "$shlib_dir/debian"
printf 'Source: ede\n\nPackage: ede\nArchitecture: any\n' > "$shlib_dir/debian/control"
# --ignore-missing-info: a library built by hand has no package to depend on
# -l: the FLTK and edelib libraries are part of the package itself
# shellcheck disable=SC2086
shlibs=$(cd "$shlib_dir" && dpkg-shlibdeps --ignore-missing-info -l"$tree/lib" -O $elfs | sed -n 's/^shlibs:Depends=//p')

mkdir -p "$stage/DEBIAN"
cat > "$stage/DEBIAN/control" <<EOF
Package: ede
Version: $version
Architecture: $arch
Maintainer: Jose Reina Leon <jreinaleon@gmail.com>
Installed-Size: $(du -sk --exclude=DEBIAN "$stage" | cut -f1)
Depends: $shlibs, $DEPENDS_EXTRA
Recommends: $RECOMMENDS
Suggests: $SUGGESTS
Section: x11
Priority: optional
Homepage: https://github.com/jreinaleon/ede
Description: Equinox Desktop Environment (EDE) on Wayland
 EDE is a small desktop environment built with FLTK: desktop, panel with
 applets, start menu, notifications and configuration tools. It runs on its
 own compositor (ede-compositor, on wlroots) and, as a second session, on
 labwc; every program is a native Wayland client (panel and desktop are
 layer-shell surfaces).
 .
 Everything is installed under /opt/ede, with its own build of FLTK. Start
 the session from a display manager ("EDE") or from a text console with
 startede-compositor. polkitd is needed for logind to let a normal user switch
 consoles, shut down and change the time.
EOF

deb="$out/ede_${version}_${arch}.deb"
dpkg-deb --build --root-owner-group "$stage" "$deb"
echo ">>> $deb"
