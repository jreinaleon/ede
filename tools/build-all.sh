#!/usr/bin/env bash
# Build and install the whole EDE desktop from its repositories (tools/repos.txt).
#
# Usage: tools/build-all.sh [--deps] [--tests] [--pull] [--prefix DIR] [--src DIR] [--only REPO...]
#   --deps        install the build and runtime dependencies with apt (Debian sid; tools/deps-build.txt and tools/deps-runtime.txt)
#   --tests       run each repository's tests (ctest) before installing it
#   --pull        update the repositories that are already cloned (git pull --ff-only)
#   --prefix DIR  installation prefix (default: /usr/local)
#   --src DIR     where the repositories are (default: the directory that holds this repository)
#   --only ...    build only these repositories (the rest must be installed already)
#
# Missing repositories are cloned from https://github.com/$EDE_OWNER (default jreinaleon).
# Environment: BUILD_DIR (default: <src>/build), FLTK_REPO and FLTK_BRANCH (see ede-fltk/build-fltk.sh),
# EDE_REPOS_FILE (the list of repositories; default tools/repos.txt; tools/repos-next.txt has
# the compositor).
# After installing, start the session from a text console with <prefix>/bin/startede-compositor.
set -euo pipefail

meta=$(cd "$(dirname "$0")/.." && pwd)
src=$(dirname "$meta")
prefix=/usr/local
deps=0; tests=0; pull=0; only=()
EDE_OWNER=${EDE_OWNER:-jreinaleon}

while [ $# -gt 0 ]; do
  case $1 in
    --deps) deps=1 ;;
    --tests) tests=1 ;;
    --pull) pull=1 ;;
    --prefix) prefix=$2; shift ;;
    --src) src=$(cd "$2" && pwd); shift ;;
    --only) shift; while [ $# -gt 0 ] && [ "${1#--}" = "$1" ]; do only+=("$1"); shift; done; continue ;;
    -h|--help) sed -n '2,14p' "$0"; exit 0 ;;
    *) echo "Unknown option: $1" >&2; exit 1 ;;
  esac
  shift
done
BUILD_DIR=${BUILD_DIR:-$src/build}
mkdir -p "$BUILD_DIR"

if [ "$deps" = 1 ]; then
  # shellcheck disable=SC2046
  sudo apt-get install -y $(grep -hvE '^\s*(#|$)' "$meta/tools/deps-build.txt" "$meta/tools/deps-runtime.txt")
fi

SUDO=""
mkdir -p "$prefix" 2>/dev/null || true
[ -w "$prefix" ] || SUDO=sudo
export PATH="$prefix/bin:$PATH"

wanted() {
  [ ${#only[@]} -eq 0 ] && return 0
  local r; for r in "${only[@]}"; do [ "$r" = "$1" ] && return 0; done; return 1
}

grep -vE '^\s*(#|$)' "${EDE_REPOS_FILE:-$meta/tools/repos.txt}" | while read -r repo; do
  wanted "$repo" || continue
  path=$(awk -F'\t' -v n="$repo" '$1 == n { print $2 }' < <("$meta/tools/components.sh"))
  if [ -n "$path" ]; then
    dir=$meta/$path   # the component is a folder of this tree (subtree)
  else
    dir=$src/$repo
    if [ ! -d "$dir/.git" ]; then
      git clone -q "https://github.com/$EDE_OWNER/$repo.git" "$dir"
    elif [ "$pull" = 1 ]; then
      git -C "$dir" pull -q --ff-only
    fi
  fi
  echo ">>> $repo"
  if [ "$repo" = ede-fltk ]; then
    "$dir/build-fltk.sh" "$BUILD_DIR" "$prefix"
    $SUDO cmake --install "$BUILD_DIR/fltk"
    continue
  fi
  # --fresh: an old cache keeps results that are wrong now (older FLTK or ede-core)
  cmake --fresh -S "$dir" -B "$BUILD_DIR/$repo" -G Ninja -DCMAKE_BUILD_TYPE=Release \
    -DCMAKE_INSTALL_PREFIX="$prefix" -DCMAKE_PREFIX_PATH="$prefix" \
    -DCMAKE_INSTALL_RPATH="$prefix/lib" > "$BUILD_DIR/$repo.cmake.log"
  cmake --build "$BUILD_DIR/$repo"
  if [ "$tests" = 1 ] && [ -f "$BUILD_DIR/$repo/CTestTestfile.cmake" ]; then
    ctest --test-dir "$BUILD_DIR/$repo" --output-on-failure
  fi
  $SUDO cmake --install "$BUILD_DIR/$repo" > /dev/null
done

echo ">>> Done. Start the session from a text console with:"
echo "    $prefix/bin/startede-compositor   (EDE compositor, Debian sid)"
