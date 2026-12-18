#!/usr/bin/env bash
# Starts a new series (x.y) of EDE in every component at once.
#
# WHY THIS EXISTS: all the components of a release share the same x.y; only the third digit
# differs, and git computes it as the number of commits since the tag `vX.Y.0` of the
# repository (cmake/EdeVersion.cmake of ede-core). So a new series is: (1) write X.Y.0 in the
# project() of every component, (2) tag that commit `vX.Y.0` in every repository and in `ede`.
# An odd minor is a development series, an even minor a release with a maintenance branch
# (docs/rules/versions-and-headers.md). Jose says when the series changes.
#
# usage:
#   tools/new-series.sh X.Y          edit the project() of the checked-out components (no git write:
#                                    review, commit on a claude/ branch in each repository and merge)
#   tools/new-series.sh --tags X.Y   print the commands that tag origin/main of every component
#                                    and of this repository (Jose runs them: the proxy of the
#                                    sessions refuses to push tags)
set -u
mode=edit
if [ "${1:-}" = "--tags" ]; then mode=tags; shift; fi
series=${1:-}
if ! [[ $series =~ ^[0-9]+\.[0-9]+$ ]]; then
  sed -n '2,19p' "$0"; exit 1
fi
cd "$(git rev-parse --show-toplevel)" || exit 2
root=$PWD

paths=$(git config -f .gitmodules --get-regexp '^submodule\..*\.path$' | awk '{print $2}')
[ -n "$paths" ] || { echo "new-series: no components in .gitmodules" >&2; exit 2; }

if [ "$mode" = tags ]; then
  owner=jreinaleon
  for p in $paths; do
    # an empty folder would make git look in the parent repository and give a wrong sha
    [ -e "$p/.git" ] || { echo "# $p: not checked out" >&2; continue; }
    url=$(git config -f .gitmodules --get "submodule.$p.url")
    name=$(basename "$url" .git)
    sha=$(git -C "$p" rev-parse origin/main 2>/dev/null) || { echo "# $name: no origin/main in $p (fetch it first)" >&2; continue; }
    echo "gh api repos/$owner/$name/git/refs -f ref=refs/tags/v$series.0 -f sha=$sha"
  done
  echo "gh api repos/$owner/ede/git/refs -f ref=refs/tags/v$series.0 -f sha=$(git rev-parse origin/main)"
  exit 0
fi

changed=0
for p in $paths; do
  cm="$p/CMakeLists.txt"
  [ -f "$cm" ] || { echo "new-series: $p has no CMakeLists.txt (not checked out?)" >&2; continue; }
  if ! grep -qE '^\s*project\(.*VERSION\s+[0-9]' "$cm"; then
    echo "new-series: $cm: no project(... VERSION x.y.z); not changed" >&2; continue
  fi
  # only the first project() of the file
  sed -i -E "0,/^\s*project\(.*VERSION\s+[0-9]/ { /^\s*project\(/ s/(VERSION\s+)[0-9]+(\.[0-9]+){1,3}/\1$series.0/ }" "$cm"
  echo "$cm -> $series.0"
  changed=$((changed + 1))
done
echo "new-series: $changed components edited. Now commit each one on a claude/ branch, merge, and run: tools/new-series.sh --tags $series"
